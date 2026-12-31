/**
 * The web outbox (GLOSSARY): the set and session writes the server has not confirmed (WS5), kept in the LocalStore
 * before a page shows them and sent until the server confirms each (WS9). A pending write leaves it only when a reply
 * confirms its `rev`, or when the server refuses it for good (P1). One per tab; every tab reads the same store.
 */
import { ApiError, type ApiClient } from '../api/client';
import type { PulledRecord, WebWrite } from '../api/types';
import type { Confirmed, LocalStore, NewPendingWrite, PendingWrite } from './localStore';
import { isUnanswered, type Replica } from './replica';
import { serverNow } from './serverClock';

/** The most records `POST /records` takes in one batch. */
export const BATCH = 100;
/** The waits after the first failure, the second, …; the last for every one after. */
export const BACKOFF_MS = [2000, 4000, 8000, 16000, 30000];
/** The tabs tell each other on it that they changed the store. */
export const CHANNEL = 'sibyl-outbox';

export interface OutboxState {
  /** Pending writes in the store. */
  waiting: number;
  /** Refused writes in the store. */
  refused: number;
  /** False when the store is in memory: what waits goes with the tab, and other tabs' writes are not seen. */
  durable: boolean;
  /** A flush is sending what waits. */
  sending: boolean;
  /**
   * The store's waiting writes have been read once and are in the snapshot (or the read failed). Until then a page
   * cannot tell a session that waits only here (logged offline, before a reload) from none.
   */
  ready: boolean;
}

export interface BroadcastChannelLike {
  postMessage(m: unknown): void;
  addEventListener(t: 'message', f: () => void): void;
  close(): void;
}

export interface OutboxOptions {
  store: LocalStore;
  api: ApiClient;
  replica: Replica;
  /** Default: a `BroadcastChannel` named `CHANNEL`, where the browser has one. */
  channel?: BroadcastChannelLike;
  /** Default: `serverNow`. */
  now?: () => number;
}

/** What is sent for a pending write: the held record with the patch over it, from the held `change_no`. */
export function toWebWrite(p: PendingWrite, held: PulledRecord | undefined): WebWrite {
  return {
    id: p.id,
    kind: p.kind,
    hidden: p.hidden ?? held?.hidden ?? false,
    data: { ...held?.data, ...p.patch },
    base_change_no: held?.change_no ?? 0,
  };
}

function openChannel(): BroadcastChannelLike | undefined {
  return typeof BroadcastChannel === 'undefined' ? undefined : new BroadcastChannel(CHANNEL);
}

/** How a batch went: sent (or refused), no more until the next flush or retry, or to be sent `halveTo` at a time. */
type Outcome = 'sent' | 'stop' | { halveTo: number };

/** Said on the console when it is the app's fault, not the server's answer, so that it is not retried unseen. */
function warnUnlessAnswer(error: unknown): void {
  if (!(error instanceof ApiError)) console.warn('web outbox:', error);
}

export class Outbox {
  private readonly store: LocalStore;
  private readonly api: ApiClient;
  private readonly replica: Replica;
  private readonly channel: BroadcastChannelLike | undefined;
  private readonly now: () => number;
  private waiting: PendingWrite[] = [];
  private confirmed: Confirmed | null = null;
  private refusedCount = 0;
  private current: OutboxState;
  private readonly listeners = new Set<() => void>();
  private flushing: Promise<void> | null = null;
  /** The flush under way found something to send. */
  private sending = false;
  /** A flush was asked for during the one under way. */
  private again = false;
  /** Failed tries since the last that was answered. */
  private failures = 0;
  private retry: ReturnType<typeof setTimeout> | undefined;
  /** Nothing is sent and no retry is set while paused; the next flush ends it. */
  private paused = false;
  /** Counts the reads of the store, so an older one never lands over a newer. */
  private reads = 0;
  private askedToKeep = false;
  /** The first read of the store has landed. */
  private readOnce = false;

  constructor({ store, api, replica, channel = openChannel(), now = serverNow }: OutboxOptions) {
    this.store = store;
    this.api = api;
    this.replica = replica;
    this.channel = channel;
    this.now = now;
    this.current = { waiting: 0, refused: 0, durable: store.durable, sending: false, ready: false };
    // Another tab changed the store.
    channel?.addEventListener('message', () => void this.reload());
    void this.reload();
  }

  /**
   * Stores the writes in one transaction, each merged into the waiting write of its record, and resolves once they are
   * stored and shown; then sends them. Rejects, showing nothing, when the store does not take them.
   */
  async enqueue(writes: NewPendingWrite[]): Promise<void> {
    if (writes.length === 0) return;
    this.askToKeep();
    const stored = await this.store.mergePending(writes, this.now());
    // Newer than any read under way, which must not land over it.
    this.reads += 1;
    let waiting = this.waiting;
    for (const write of stored) {
      const at = waiting.findIndex((w) => w.id === write.id);
      waiting = at < 0 ? [...waiting, write] : waiting.with(at, write);
    }
    this.show(waiting, this.refusedCount);
    this.tell();
    // What another tab changed meanwhile.
    void this.reload();
    void this.flush();
  }

  /** In queue order, as last read from the store. */
  pending(): PendingWrite[] {
    return this.waiting;
  }

  /**
   * The newest `change_no` a write of any tab was confirmed at, for the replica's database (0 for none, or one of
   * another database). Read from the store.
   */
  async confirmedChangeNo(): Promise<number> {
    const held = await this.store.confirmed().catch(() => null);
    this.takeConfirmed(held);
    return this.confirmedSeen();
  }

  /** `confirmedChangeNo` as last read; the listeners are told when it moves. */
  confirmedSeen(): number {
    const held = this.confirmed;
    return held !== null && held.dbId === this.replica.getDbId() ? held.changeNo : 0;
  }

  /** Sends what waits, batch by batch. One at a time: a call during a flush runs one more after it. Never rejects. */
  flush(): Promise<void> {
    this.paused = false;
    if (this.flushing !== null) {
      this.again = true;
      return this.flushing;
    }
    this.flushing = this.run();
    return this.flushing;
  }

  /**
   * Nothing more is sent until the next `flush` (the app is closed for a login). A request under way finishes and its
   * reply is taken; no further batch follows, and a `stale` one refreshes nothing.
   */
  pause(): void {
    this.paused = true;
    clearTimeout(this.retry);
  }

  state(): OutboxState {
    return this.current;
  }

  subscribe(listener: () => void): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }

  private async run(): Promise<void> {
    try {
      do {
        this.again = false;
        await this.sendAll().catch((error: unknown) => {
          warnUnlessAnswer(error);
          this.backOff();
        });
      } while (this.again);
    } finally {
      this.flushing = null;
      this.sending = false;
      this.changed();
    }
  }

  private async sendAll(): Promise<void> {
    clearTimeout(this.retry);
    let limit = BATCH;
    for (;;) {
      // Read each time: another tab may have sent or added some.
      const queue = await this.store.outbox();
      if (queue.length === 0) {
        this.failures = 0;
        return;
      }
      this.sending = true;
      this.changed();
      const batch = queue.slice(0, limit);
      const outcome = await this.send(batch);
      if (outcome === 'stop') return;
      if (outcome === 'sent') this.failures = 0;
      else limit = outcome.halveTo;
    }
  }

  /** `retryStale`: a 409 refreshes the replica and sends once more. */
  private async send(batch: PendingWrite[], retryStale = true): Promise<Outcome> {
    if (this.paused) return 'stop';
    // The patches go over the records as held now.
    const writes = batch.map((p) => toWebWrite(p, this.replica.heldRecord(p.id)));
    let reply;
    try {
      reply = await this.api.writeRecords(writes);
    } catch (error) {
      return this.failed(batch, error, retryStale);
    }
    await this.replica.accept(reply);
    // Kept with the removal, for every tab: the live state's `change_no` reaching it covers this write.
    const changeNo = Math.max(0, ...reply.records.map((r) => r.change_no));
    const confirmed = changeNo > 0 ? { dbId: reply.db_id, changeNo } : undefined;
    // A write merged since it was sent stays: its newer rev is still to be sent.
    for (const p of batch) await this.store.removePending(p.id, p.rev, confirmed);
    await this.storeChanged();
    return 'sent';
  }

  /**
   * The entries of `sent` as queued now: another tab may have merged a newer rev (which holds the older patch) or had
   * it confirmed (gone). Sent again as they were, an older patch would go over the newer version.
   */
  private async queuedNow(sent: PendingWrite[]): Promise<PendingWrite[]> {
    const queued = new Map((await this.store.outbox()).map((w) => [w.id, w]));
    return sent.flatMap((p) => queued.get(p.id) ?? []);
  }

  /** Sends what of `sent` is queued now; nothing to send counts as sent. */
  private async sendAgain(sent: PendingWrite[], retryStale: boolean): Promise<Outcome> {
    const batch = await this.queuedNow(sent);
    return batch.length === 0 ? 'sent' : this.send(batch, retryStale);
  }

  private async failed(batch: PendingWrite[], error: unknown, retryStale: boolean): Promise<Outcome> {
    warnUnlessAnswer(error);
    if (isUnanswered(error)) this.replica.noteUnanswered();
    else if (error instanceof ApiError) this.replica.noteAnswered();
    if (!(error instanceof ApiError) || isUnanswered(error)) return this.backOff();
    // The app goes to the login, whose next flush sends them.
    if (error.status === 401) return 'stop';
    if (error.status === 409 && error.code === 'stale') {
      if (!retryStale) return this.backOff();
      if (this.paused) return 'stop';
      try {
        await this.replica.refresh();
      } catch (refreshError) {
        warnUnlessAnswer(refreshError);
        return refreshError instanceof ApiError && refreshError.status === 401 ? 'stop' : this.backOff();
      }
      return this.sendAgain(batch, false);
    }
    const index = error.index;
    if (error.status === 422 && index !== undefined && index >= 0 && index < batch.length) {
      // Those before it go alone first; those after it go on in the next batch.
      const before = index > 0 ? await this.sendAgain(batch.slice(0, index), retryStale) : 'sent';
      await this.refuse(batch[index]!, error);
      return before;
    }
    if (error.status === 413) {
      if (batch.length > 1) return { halveTo: Math.ceil(batch.length / 2) };
      await this.refuse(batch[0]!, error);
      return 'sent';
    }
    // Anything else may pass: kept, and tried again.
    return this.backOff();
  }

  /** Into the refused writes; a newer rev of the record stays waiting. */
  private async refuse(p: PendingWrite, error: ApiError): Promise<void> {
    await this.store.refuse({ ...p, error: error.code, detail: error.detail, refusedAtMs: this.now() });
    await this.storeChanged();
  }

  private backOff(): Outcome {
    const wait = BACKOFF_MS[Math.min(this.failures, BACKOFF_MS.length - 1)];
    this.failures += 1;
    clearTimeout(this.retry);
    if (!this.paused) this.retry = setTimeout(() => void this.flush(), wait);
    return 'stop';
  }

  private async storeChanged(): Promise<void> {
    this.tell();
    await this.reload();
  }

  private tell(): void {
    this.channel?.postMessage('changed');
  }

  /** Reads the store again. Never rejects: on a store that cannot be read what is shown stays. */
  private async reload(): Promise<void> {
    const read = ++this.reads;
    try {
      const [waiting, refused, confirmed] = await Promise.all([
        this.store.outbox(),
        this.store.refused(),
        this.store.confirmed().catch(() => null),
      ]);
      if (read !== this.reads) return; // a newer read lands instead
      this.readOnce = true;
      this.takeConfirmed(confirmed);
      this.show(waiting, refused.length);
      this.changed();
    } catch (error) {
      // Shown as it was: nothing more will come of waiting.
      warnUnlessAnswer(error);
      this.readOnce = true;
      this.changed();
    }
  }

  private takeConfirmed(held: Confirmed | null): void {
    if (JSON.stringify(held) === JSON.stringify(this.confirmed)) return;
    this.confirmed = held;
    for (const listener of this.listeners) listener();
  }

  private show(waiting: PendingWrite[], refused: number): void {
    // Read again with nothing changed: nobody is told.
    if (refused === this.refusedCount && JSON.stringify(waiting) === JSON.stringify(this.waiting)) return;
    this.waiting = waiting;
    this.refusedCount = refused;
    this.replica.showPending(waiting);
    this.changed();
  }

  /** Tells the listeners when the state changed. The replica tells its own of the pending writes. */
  private changed(): void {
    const { waiting, refusedCount, sending, current, readOnce: ready } = this;
    const same = current.refused === refusedCount && current.sending === sending && current.ready === ready;
    if (current.waiting === waiting.length && same) return;
    this.current = { waiting: waiting.length, refused: refusedCount, durable: this.store.durable, sending, ready };
    for (const listener of this.listeners) listener();
  }

  /** On the first write, where the browser can: data kept under storage pressure. */
  private askToKeep(): void {
    if (this.askedToKeep || !this.store.durable) return;
    this.askedToKeep = true;
    if (typeof navigator !== 'undefined' && typeof navigator.storage?.persist === 'function') {
      navigator.storage.persist().catch(() => {});
    }
  }
}
