/**
 * The web app's in-memory copy of every record (GLOSSARY "Replica"), pulled with `/changes` and kept in the replica
 * cache. Pages read snapshots of it, with the web outbox's pending writes over the held records. An edit of an
 * exercise, a routine, equipment or settings goes to the server first and the replica takes the stored version.
 */
import { ApiError, type ApiClient } from '../api/client';
import type { ChangesPage, PulledRecord, WebWrite, WriteReply } from '../api/types';
import { memoryStore, type LocalStore, type PendingWrite } from './localStore';
import {
  defaultSettings,
  parseRecord,
  SEED_ROTATION_ID,
  SEED_SETTINGS_ID,
  type Exercise,
  type Handle,
  type HaSettings,
  type LoggedSet,
  type Parsed,
  type RestChange,
  type Rotation,
  type Routine,
  type Session,
  type TrainingSettings,
  type TriggerButton,
  type WeightPlate,
} from './records';
import { restoreServerOffset, serverNow, serverOffset } from './serverClock';
import { loggedOut } from './sessionMarks';

/** Every record by kind, hidden ones included. Never changed in place: a change makes a new one. */
export interface Snapshot {
  exercises: Exercise[];
  routines: Routine[];
  rotation: Rotation | null;
  settings: TrainingSettings;
  sessions: Session[];
  sets: LoggedSet[];
  plates: WeightPlate[];
  handles: Handle[];
  /** Read through `readHaSettings` (`haSettings.ts`). */
  haSettings: HaSettings[];
  /** Read through `readTriggers` (`haSettings.ts`). */
  triggers: TriggerButton[];
  /** GLOSSARY "Rest change": the newest version of each, hidden ones too. */
  restChanges: RestChange[];
}

/** A save refused because a record changed since it was read. The replica is refreshed by then. */
export class StaleError extends Error {
  constructor(
    /** The record of the batch, from 0. */
    readonly index: number,
  ) {
    super('stale');
    this.name = 'StaleError';
  }
}

const PAGE = 500;

/** The server did not answer, or failed (5xx). */
export function isUnanswered(error: unknown): boolean {
  return error instanceof ApiError && (error.code === 'offline' || error.status >= 500);
}

export interface ReplicaOptions {
  /** Where the replica cache is kept. */
  store?: LocalStore;
}

type Value<K extends Parsed['kind']> = Extract<Parsed, { kind: K }>['value'];

/** Of the records there is one of: the latest visible one, as the server picks the settings. */
function latest<T extends Rotation | TrainingSettings>(all: T[]): T | undefined {
  return all.filter((v) => !v.hidden).sort((a, b) => a.changedAtMs - b.changedAtMs || a.changeNo - b.changeNo).at(-1);
}

function byName<T extends { name: string; id: string }>(all: T[]): T[] {
  return all.sort((a, b) => a.name.localeCompare(b.name, 'en') || a.id.localeCompare(b.id));
}

/** The settings when no visible record holds them: the defaults, written over the seed's record. */
function fallbackSettings(held: TrainingSettings | undefined): TrainingSettings {
  return {
    id: SEED_SETTINGS_ID,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    ...held,
    ...defaultSettings,
    hidden: false,
  };
}

/** The rotation when its only record is hidden: an empty one, written over that record from its base. */
function fallbackRotation(held: Rotation | undefined): Rotation | null {
  return held === undefined ? null : { ...held, routineIds: [], hidden: false };
}

export function buildSnapshot(records: Iterable<PulledRecord>): Snapshot {
  const parsed = Array.from(records, parseRecord);
  const of = <K extends Parsed['kind']>(kind: K): Value<K>[] =>
    parsed.flatMap((p) => (p?.kind === kind ? [p.value as Value<K>] : []));
  const settings = of('settings');
  const rotations = of('rotation');
  return {
    exercises: byName(of('exercise')),
    routines: byName(of('routine')),
    rotation: latest(rotations) ?? fallbackRotation(rotations.find((r) => r.id === SEED_ROTATION_ID)),
    settings: latest(settings) ?? fallbackSettings(settings.find((s) => s.id === SEED_SETTINGS_ID)),
    sessions: of('session'),
    sets: of('set'),
    plates: of('weight_chip'),
    handles: of('handle'),
    haSettings: of('ha_settings'),
    triggers: of('trigger'),
    restChanges: of('rest_change'),
  };
}

/** How a pending write shows: over the held version, or as a new record without a `change_no` yet. */
function pendingOver(write: PendingWrite, held: PulledRecord | undefined): PulledRecord {
  const unheld = { id: write.id, changed_at_ms: write.queuedAtMs, approx: false, writer: '', change_no: 0 };
  return {
    ...(held ?? unheld),
    // A session's hide not yet sent counts as newer than every set, so none brings the session back meanwhile (R22).
    ...(write.hidden === true && write.kind === 'session' && { changed_at_ms: Number.MAX_SAFE_INTEGER }),
    kind: write.kind,
    hidden: write.hidden ?? held?.hidden ?? false,
    data: { ...held?.data, ...write.patch },
  };
}

export class Replica {
  private records = new Map<string, PulledRecord>();
  private cursor = 0;
  private dbId: string | null = null;
  private cache: Snapshot | null = null;
  private readonly listeners = new Set<() => void>();
  private queue: Promise<unknown> = Promise.resolve();
  private unanswered = false;
  private failedLoad = false;
  private readonly exchangeListeners = new Set<() => void>();
  /** How far a whole pull came before it failed, for the next one to go on from (same epoch, same database). */
  private partial: { at: number; dbId: string; records: Map<string, PulledRecord>; next: number } | null = null;
  /** A refresh asked for and not begun yet: another ask joins it, so a server that hangs gets no queue of them (I1). */
  private queuedRefresh: Promise<void> | null = null;
  /** Counts the clears: what was asked for before the last one no longer lands. */
  private epoch = 0;
  /** From a `clear` to the next `load` or `restore`: nothing is pulled, taken or written to the cache. */
  private closed = false;
  /** Off once a write to the cache failed, until the next `clear`. */
  private caching = true;
  /** Who logged in last, kept in the cache for a start without the server. */
  private username = '';
  /** When the session ends, by the server's clock; kept with the username. */
  private sessionExpiresAtMs: number | null = null;
  /** The web outbox's, shown over the records. */
  private pending: readonly PendingWrite[] = [];
  /** Where the replica cache is kept, and the web outbox with it. */
  readonly store: LocalStore;

  constructor(
    readonly api: ApiClient,
    { store = memoryStore() }: ReplicaOptions = {},
  ) {
    this.store = store;
  }

  /**
   * Takes what the cache holds, when nothing is held yet, without the server. The cached username, or `null`. With
   * `offline` (no server to ask who this is) a cache whose session has ended is erased instead.
   */
  restore({ offline = false } = {}): Promise<string | null> {
    this.closed = false;
    const at = this.epoch;
    const result = this.queue.then(() => this.readCache(at, offline));
    this.queue = result;
    return result;
  }

  /**
   * Once the session is confirmed: the cache first, then what changed since its cursor; without one, every record from
   * the start. `username` and `sessionExpiresAtMs` are the confirmed session's.
   */
  load(username?: string, sessionExpiresAtMs: number | null = null): Promise<void> {
    this.closed = false;
    const at = this.epoch;
    return this.inTurn(at, async () => {
      if (loggedOut.isSet()) await this.startCacheAnew(at);
      await this.readCache(at);
      if (at === this.epoch && username !== undefined) {
        this.username = username;
        this.sessionExpiresAtMs = sessionExpiresAtMs;
      }
      await this.pullNew(at);
    });
  }

  /** What changed since the last pull. One asked for while another waits its turn is that one. */
  refresh(): Promise<void> {
    if (this.queuedRefresh !== null) return this.queuedRefresh;
    const at = this.epoch;
    const queued = this.inTurn(at, () => {
      if (this.queuedRefresh === queued) this.queuedRefresh = null;
      return this.pullNew(at);
    });
    this.queuedRefresh = queued;
    return queued;
  }

  /**
   * Forgets every record, here and in the cache, at the end of a session. Until the next load or restore nothing is
   * pulled, taken or cached; the next load pulls from the start. The cache is not read again before the next login.
   * Resolves true once it is erased, false when it could not be.
   */
  clear(): Promise<boolean> {
    this.epoch += 1;
    this.closed = true;
    this.queuedRefresh = null;
    this.partial = null;
    this.records = new Map();
    this.cursor = 0;
    this.dbId = null;
    this.unanswered = false;
    this.failedLoad = false;
    this.username = '';
    this.sessionExpiresAtMs = null;
    this.caching = true;
    // First: it holds even if the tab closes, or the erase fails.
    loggedOut.set();
    // Asked for now, so it runs after every write to the cache already under way.
    const erased = this.erase();
    this.changed();
    return erased;
  }

  /** Writes to the server and takes the stored versions. Throws `StaleError` when a record changed meanwhile. */
  save(writes: WebWrite[]): Promise<PulledRecord[]> {
    const at = this.epoch;
    return this.inTurn(at, async () => {
      let reply;
      try {
        reply = await this.api.writeRecords(writes);
      } catch (error) {
        if (!(error instanceof ApiError && error.status === 409 && error.code === 'stale')) throw error;
        // Offline by now: the next refresh brings it.
        await this.pullNew(at).catch(() => {});
        throw new StaleError(error.index ?? 0);
      }
      await this.take(at, reply);
      return reply.records;
    });
  }

  /** Takes the stored versions of a write the web outbox sent, as `save` does. Never rejects. */
  accept(reply: WriteReply): Promise<void> {
    const at = this.epoch;
    return this.inTurn(at, () => this.take(at, reply));
  }

  /** The web outbox's pending writes, in its order: the snapshot shows them over the held records. */
  showPending(pending: readonly PendingWrite[]): void {
    this.pending = pending;
    this.changed();
  }

  /** The `change_no` pulled up to. */
  getCursor(): number {
    return this.cursor;
  }

  /** The database the records are of; `null` before any is known. */
  getDbId(): string | null {
    return this.dbId;
  }

  /** The version the server sent last, without a pending write over it. */
  heldRecord(id: string): PulledRecord | undefined {
    return this.records.get(id);
  }

  snapshot(): Snapshot {
    this.cache ??= buildSnapshot(this.shown());
    return this.cache;
  }

  subscribe(listener: () => void): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }

  /** The server did not answer the last load, refresh or save, or failed it (5xx). */
  offline(): boolean {
    return this.unanswered;
  }

  /** The web outbox's send got no answer: the banner need not wait for the next refresh to say so. */
  noteUnanswered(): void {
    this.unanswered = true;
    this.tellExchange();
  }

  /** The server answered the web outbox, a refusal too: it is reached again. */
  noteAnswered(): void {
    if (!this.unanswered) return;
    this.unanswered = false;
    this.tellExchange();
  }

  /** A pull has succeeded: until then an empty snapshot says nothing about the database. */
  loaded(): boolean {
    return this.dbId !== null;
  }

  /** Nothing is loaded yet, and the last try failed. */
  loadError(): boolean {
    return this.failedLoad;
  }

  /** Told after every load, refresh and save, whether it changed a record or not. */
  subscribeExchanges(listener: () => void): () => void {
    this.exchangeListeners.add(listener);
    return () => {
      this.exchangeListeners.delete(listener);
    };
  }

  /** One exchange with the server at a time, so an older answer never lands on a newer one. */
  private inTurn<T>(at: number, task: () => Promise<T>): Promise<T> {
    const result = this.queue.then(task).then(
      (value) => {
        this.exchanged(at);
        return value;
      },
      (error: unknown) => {
        this.exchanged(at, { error });
        throw error;
      },
    );
    this.queue = result.catch(() => {});
    return result;
  }

  private exchanged(at: number, failure?: { error: unknown }): void {
    // One begun before `clear` says nothing about what is held now.
    if (at === this.epoch) {
      const error = failure?.error;
      this.unanswered = isUnanswered(error);
      this.failedLoad = failure !== undefined && !this.loaded();
    }
    this.tellExchange();
  }

  private tellExchange(): void {
    // On their own turn: one that throws must not fail the exchange it is told of.
    for (const listener of this.exchangeListeners) queueMicrotask(listener);
  }

  private async erase(): Promise<boolean> {
    for (let attempt = 0; attempt < 2; attempt++) {
      try {
        await this.store.clearReplica();
        return true;
      } catch {
        // Once more.
      }
    }
    return false;
  }

  /** At a login after a log-out: the old copy goes before anything is cached again. */
  private async startCacheAnew(at: number): Promise<void> {
    if (at !== this.epoch) return;
    const erased = await this.erase();
    if (at !== this.epoch) return;
    if (erased) loggedOut.unset();
    // Nothing is added to a copy that stayed.
    else this.caching = false;
  }

  /** The stored versions a write was answered with. Never rejects. */
  private async take(at: number, reply: WriteReply): Promise<void> {
    if (at !== this.epoch || this.closed) return;
    if (this.dbId !== null && reply.db_id !== this.dbId) {
      // The write is stored: a failed reload must not look like a failed save.
      await this.pullAll(at).catch(() => {});
      return;
    }
    if (this.apply(this.records, reply.records)) this.changed();
    // The cursor stays.
    if (this.dbId !== null) await this.keep(at, reply.records, this.cursor, this.cursor, this.dbId);
  }

  /** The records with the pending writes over them. */
  private shown(): Iterable<PulledRecord> {
    if (this.pending.length === 0) return this.records.values();
    const shown = new Map(this.records);
    for (const write of this.pending) shown.set(write.id, pendingOver(write, this.records.get(write.id)));
    return shown.values();
  }

  /** Never rejects: a cache that cannot be read is pulled over. */
  private async readCache(at: number, offline = false): Promise<string | null> {
    if (at === this.epoch && this.dbId === null) {
      try {
        if (loggedOut.isSet()) {
          await this.erase();
          return null;
        }
        const { records, meta } = await this.store.loadReplica();
        if (at === this.epoch && meta !== null) {
          // Before the session's end is judged by it.
          if (meta.serverOffsetMs !== null) restoreServerOffset(meta.serverOffsetMs);
          const expires = meta.sessionExpiresAtMs ?? null;
          // With no end known, it counts as ended.
          if (offline && (expires === null || serverNow() >= expires)) {
            await this.clear();
            return null;
          }
          this.records = new Map(records.map((record) => [record.id, record]));
          this.cursor = meta.cursor;
          this.dbId = meta.dbId;
          this.username = meta.username;
          this.sessionExpiresAtMs = expires;
          this.changed();
        }
      } catch {
        // Nothing held: the pull starts from 0.
      }
    }
    return at === this.epoch && this.dbId !== null ? this.username : null;
  }

  /**
   * Puts what the server just sent, pulled after `from`, into the cache with the cursor it brings the records to. Never
   * rejects.
   */
  private async keep(at: number, records: PulledRecord[], from: number, cursor: number, dbId: string): Promise<void> {
    if (!this.caching || this.closed || at !== this.epoch) return;
    const { username, sessionExpiresAtMs } = this;
    const meta = { cursor, dbId, serverOffsetMs: serverOffset(), username, sessionExpiresAtMs };
    try {
      await this.store.savePage(records, meta, from);
    } catch {
      // Nothing of it was written. A page missing under a later cursor would never be pulled again: cache no more.
      if (at === this.epoch) this.caching = false;
    }
  }

  private async pullAll(at: number): Promise<void> {
    while (at === this.epoch && !this.closed) {
      // A whole pull that failed part way (a slow or flaky first sync) goes on from its last page, not from 0 (R1).
      const resumed = this.partial?.at === at ? this.partial : null;
      this.partial = null;
      const records = resumed?.records ?? new Map<string, PulledRecord>();
      let dbId = resumed?.dbId ?? null;
      let from = resumed?.next ?? 0;
      let page: ChangesPage;
      do {
        page = await this.api.changes(from, PAGE);
        if (at !== this.epoch) return;
        const db = (dbId ??= page.db_id);
        // One of another database came from this one's cursor: it is not the whole of anything.
        if (page.db_id !== db) break;
        this.apply(records, page.records);
        await this.keep(at, page.records, from, page.next, db);
        from = page.next;
        this.partial = { at, dbId: db, records, next: from };
      } while (at === this.epoch && page.more);
      this.partial = null;
      if (at !== this.epoch) return;
      // A backup restored between two pages: start over.
      if (page.db_id !== dbId) continue;
      this.records = records;
      this.cursor = page.next;
      this.dbId = page.db_id;
      this.changed();
      return;
    }
  }

  private async pullNew(at: number): Promise<void> {
    if (at !== this.epoch || this.closed) return;
    if (this.dbId === null) return this.pullAll(at);
    let more = true;
    while (more) {
      const from = this.cursor;
      const page = await this.api.changes(from, PAGE);
      if (at !== this.epoch) return;
      // Another database (a restored backup): nothing held counts any more.
      if (page.db_id !== this.dbId) return this.pullAll(at);
      this.cursor = page.next;
      if (this.apply(this.records, page.records)) this.changed();
      await this.keep(at, page.records, from, page.next, page.db_id);
      if (at !== this.epoch) return;
      more = page.more;
    }
  }

  /** Takes each record that is newer than the held one; true when one was. */
  private apply(into: Map<string, PulledRecord>, records: PulledRecord[]): boolean {
    let took = false;
    for (const record of records) {
      const held = into.get(record.id);
      if (held !== undefined && held.change_no >= record.change_no) continue;
      into.set(record.id, record);
      took = true;
    }
    return took;
  }

  private changed(): void {
    this.cache = null;
    for (const listener of this.listeners) listener();
  }
}
