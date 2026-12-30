/**
 * What the web app keeps in the browser: the replica cache (GLOSSARY) and the web outbox with its refused writes. In
 * IndexedDB, or in memory in a browser without it. Imports nothing that runs: the browser test bundles it alone.
 */
import type { PulledRecord } from '../api/types';

export interface ReplicaMeta {
  cursor: number;
  dbId: string;
  serverOffsetMs: number | null;
  username: string;
  /** When the session ends, by the server's clock: without the server the cache is shown only until then. */
  sessionExpiresAtMs: number | null;
}

export interface PendingWrite {
  id: string;
  kind: 'set' | 'session' | 'rest_change';
  patch: Record<string, unknown>;
  hidden?: boolean;
  rev: number;
  queuedAtMs: number;
}

/** A write as a page makes it: the outbox gives it its `rev` and its queue time. */
export type NewPendingWrite = Omit<PendingWrite, 'rev' | 'queuedAtMs'>;

/**
 * `write` over the waiting write of its record (patch over patch, the queue time kept), else a new one, with `rev`. A
 * store gives each a rev above every one it gave before (ruling R13): one reused after its entry left would let a late
 * reply or refusal of the old one take the new one out.
 */
export function mergedPending(
  held: PendingWrite | undefined,
  write: NewPendingWrite,
  queuedAtMs: number,
  rev: number,
): PendingWrite {
  const hidden = write.hidden ?? held?.hidden;
  return {
    id: write.id,
    kind: write.kind,
    patch: { ...held?.patch, ...write.patch },
    ...(hidden === undefined ? {} : { hidden }),
    rev,
    queuedAtMs: held?.queuedAtMs ?? queuedAtMs,
  };
}

/** The rev after the store's count `given`, above every rev waiting too (a store from before the count, or `putPending`). */
function nextRev(given: number, waiting: Iterable<PendingWrite>): number {
  let last = given;
  for (const write of waiting) last = Math.max(last, write.rev);
  return last + 1;
}

export interface RefusedWrite extends PendingWrite {
  error: string;
  detail: string;
  refusedAtMs: number;
}

/** Each write is one transaction: when its promise resolves it is stored, on disk for a durable store. */
export interface LocalStore {
  /** False for the in-memory store: what it holds goes with the tab. */
  readonly durable: boolean;
  loadReplica(): Promise<{ records: PulledRecord[]; meta: ReplicaMeta | null }>;
  /**
   * Keeps what was pulled after the cursor `from`, with `meta.cursor` the cursor it brings it to, so that the cache
   * always holds every change up to its cursor, whichever tab wrote last. From 0 the page starts the cache, replacing
   * one of another database. Otherwise it is written only over a cache of its database whose cursor reaches `from`;
   * over any other (erased, behind, another database) nothing is written.
   */
  savePage(records: PulledRecord[], meta: ReplicaMeta, from: number): Promise<void>;
  /** The records and the meta only: the outbox and the refused writes stay (P1). */
  clearReplica(): Promise<void>;
  /** In queue order: a newer write to a waiting record keeps its place. */
  outbox(): Promise<PendingWrite[]>;
  putPending(write: PendingWrite): Promise<void>;
  /**
   * In one transaction, each write merged into the waiting write of its record (`mergedPending`, keeping its place) or
   * queued last. Each rev is taken from a store-wide counter in the same transaction and is never reused, whether or
   * not the outbox was emptied or the replica erased. Resolves with them as stored, one per write given.
   */
  mergePending(writes: NewPendingWrite[], queuedAtMs: number): Promise<PendingWrite[]>;
  /**
   * Only while the waiting write is still that `rev`; true when it was taken out. `confirmed`: the reply's newest
   * `change_no`, kept in the same transaction as the newest of its database (another database's starts over), whether
   * or not the write was still waiting.
   */
  removePending(id: string, rev: number, confirmed?: Confirmed): Promise<boolean>;
  /** The newest confirmed `change_no` any tab kept, with its database; `null` before any. */
  confirmed(): Promise<Confirmed | null>;
  /** Into the refused writes and out of the outbox, where a newer `rev` of the record stays waiting. */
  refuse(write: RefusedWrite): Promise<void>;
  refused(): Promise<RefusedWrite[]>;
}

/** A write the server stored: its database and the reply's newest `change_no`. */
export interface Confirmed {
  dbId: string;
  changeNo: number;
}

/** What `confirmed` holds after `next`: the newer of its database, or `next` for another. */
function newerConfirmed(held: Confirmed | null | undefined, next: Confirmed): Confirmed {
  return held && held.dbId === next.dbId && held.changeNo >= next.changeNo ? held : next;
}

/** Whether a page pulled after `from` may go over the cache that `held` describes. */
function follows(held: ReplicaMeta | null, page: ReplicaMeta, from: number): boolean {
  return from === 0 || (held !== null && held.dbId === page.dbId && held.cursor >= from);
}

export function memoryStore(): LocalStore {
  const records = new Map<string, PulledRecord>();
  let held: ReplicaMeta | null = null;
  // A Map keeps the order of first insertion: the queue order.
  const waiting = new Map<string, PendingWrite>();
  const refusals: RefusedWrite[] = [];
  /** The last rev given. */
  let revs = 0;
  let confirmed: Confirmed | null = null;
  // Copies in and out, as IndexedDB gives.
  const copy = <T>(value: T): T => structuredClone(value);

  return {
    durable: false,
    async loadReplica() {
      return copy({ records: [...records.values()], meta: held });
    },
    async savePage(page, meta, from) {
      if (!follows(held, meta, from)) return;
      if (held !== null && held.dbId !== meta.dbId) records.clear();
      for (const record of page) records.set(record.id, copy(record));
      held = copy(meta);
    },
    async clearReplica() {
      records.clear();
      held = null;
    },
    async outbox() {
      return copy([...waiting.values()]);
    },
    async putPending(write) {
      waiting.set(write.id, copy(write));
    },
    async mergePending(writes, queuedAtMs) {
      return writes.map((write) => {
        revs = nextRev(revs, waiting.values());
        const merged = mergedPending(waiting.get(write.id), write, queuedAtMs, revs);
        waiting.set(write.id, copy(merged));
        return copy(merged);
      });
    },
    async removePending(id, rev, next) {
      if (next) confirmed = newerConfirmed(confirmed, next);
      return waiting.get(id)?.rev === rev && waiting.delete(id);
    },
    async confirmed() {
      return copy(confirmed);
    },
    async refuse(write) {
      if (waiting.get(write.id)?.rev === write.rev) waiting.delete(write.id);
      refusals.push(copy(write));
    },
    async refused() {
      return copy(refusals);
    },
  };
}

const NAME = 'sibyl-workout';
const VERSION = 1;
const META_KEY = 'replica';
/** In `meta` too, the last pending-write rev given. Not the replica's: an erase leaves it. */
const REV_KEY = 'revs';
/** In `meta` too, the newest confirmed `change_no` (`Confirmed`), shared by every tab. */
const CONFIRMED_KEY = 'confirmed';
/** An open that has not answered by now is taken as never answering (seen in WebKit). */
export const OPEN_TIMEOUT_MS = 3000;

type StoreName = 'records' | 'meta' | 'outbox' | 'refused';

/** A waiting write as stored: `seq` gives the queue order, which the record id as key does not. */
type Queued = PendingWrite & { seq: number };

function unqueued({ seq, ...write }: Queued): PendingWrite {
  void seq;
  return write;
}

function open(name: string): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(name, VERSION);
    let givenUp = false;
    const giveUp = (reason: string) => {
      givenUp = true;
      clearTimeout(timer);
      reject(new Error(reason));
    };
    const timer = setTimeout(() => giveUp('open timed out'), OPEN_TIMEOUT_MS);
    // An older version of the app, in another tab, holds the database.
    request.onblocked = () => giveUp('open blocked');
    request.onupgradeneeded = () => {
      const db = request.result;
      db.createObjectStore('records', { keyPath: 'id' });
      db.createObjectStore('meta');
      db.createObjectStore('outbox', { keyPath: 'id' });
      db.createObjectStore('refused', { autoIncrement: true });
    };
    request.onsuccess = () => {
      // Too late: nobody uses this connection, and it must not block a later upgrade.
      if (givenUp) return request.result.close();
      clearTimeout(timer);
      resolve(request.result);
    };
    request.onerror = () => {
      clearTimeout(timer);
      reject(request.error);
    };
  });
}

/**
 * Runs `work` in one transaction and resolves with what it returns once the transaction has completed. The requests are
 * made in this turn, so transactions run in the order of the calls.
 */
function transact<T>(
  db: IDBDatabase,
  stores: StoreName[],
  mode: IDBTransactionMode,
  work: (store: (name: StoreName) => IDBObjectStore) => () => T,
): Promise<T> {
  return new Promise((resolve, reject) => {
    // A browser that does not know `durability` ignores it.
    const transaction = db.transaction(stores, mode, { durability: 'strict' });
    let result: () => T;
    transaction.oncomplete = () => resolve(result());
    transaction.onabort = () => reject(transaction.error ?? new Error('transaction aborted'));
    try {
      result = work((name) => transaction.objectStore(name));
    } catch (error) {
      // What was asked for before the throw must not be committed by itself.
      transaction.abort();
      reject(error);
    }
  });
}

/** Calls `then` with the request's result, inside its transaction. */
function read<T>(request: IDBRequest<T>, then: (value: T) => void): void {
  request.onsuccess = () => then(request.result);
}

export async function openIdbStore(name = NAME): Promise<LocalStore> {
  const db = await open(name);
  // A later version of the app, in another tab, may then upgrade.
  db.onversionchange = () => db.close();

  const eraseAtOnce = () =>
    transact(db, ['records', 'meta'], 'readwrite', (store) => {
      store('records').clear();
      // The count of revs stays.
      store('meta').delete(META_KEY);
      return () => undefined;
    });
  // Should that fail: the meta first, since without it nothing is read, then the records one by one. Never the
  // database, which holds the outbox too.
  const eraseInParts = async () => {
    await transact(db, ['meta'], 'readwrite', (store) => {
      store('meta').delete(META_KEY);
      return () => undefined;
    });
    await transact(db, ['records'], 'readwrite', (store) => {
      read(store('records').getAllKeys(), (keys) => {
        for (const key of keys) store('records').delete(key);
      });
      return () => undefined;
    });
  };

  return {
    durable: true,
    loadReplica: () =>
      transact(db, ['records', 'meta'], 'readonly', (store) => {
        const records = store('records').getAll() as IDBRequest<PulledRecord[]>;
        const meta = store('meta').get(META_KEY) as IDBRequest<ReplicaMeta | undefined>;
        return () => ({ records: records.result, meta: meta.result ?? null });
      }),
    savePage: (page, meta, from) =>
      transact(db, ['records', 'meta'], 'readwrite', (store) => {
        read(store('meta').get(META_KEY) as IDBRequest<ReplicaMeta | undefined>, (held) => {
          if (!follows(held ?? null, meta, from)) return;
          if (held !== undefined && held.dbId !== meta.dbId) store('records').clear();
          for (const record of page) store('records').put(record);
          store('meta').put(meta, META_KEY);
        });
        return () => undefined;
      }),
    clearReplica: () => eraseAtOnce().catch(eraseInParts),
    outbox: () =>
      transact(db, ['outbox'], 'readonly', (store) => {
        const all = store('outbox').getAll() as IDBRequest<Queued[]>;
        return () => all.result.sort((a, b) => a.seq - b.seq).map(unqueued);
      }),
    putPending: (write) =>
      transact(db, ['outbox'], 'readwrite', (store) => {
        read(store('outbox').getAll() as IDBRequest<Queued[]>, (all) => {
          const seq = all.find((w) => w.id === write.id)?.seq ?? Math.max(0, ...all.map((w) => w.seq)) + 1;
          store('outbox').put({ ...write, seq });
        });
        return () => undefined;
      }),
    mergePending: (writes, queuedAtMs) =>
      transact(db, ['outbox', 'meta'], 'readwrite', (store) => {
        const stored: PendingWrite[] = [];
        const given = store('meta').get(REV_KEY) as IDBRequest<number | undefined>;
        // Requests of one transaction answer in order: the count is read by then.
        read(store('outbox').getAll() as IDBRequest<Queued[]>, (all) => {
          const held = new Map(all.map((w) => [w.id, w]));
          let last = Math.max(0, ...all.map((w) => w.seq));
          let revs = given.result ?? 0;
          for (const write of writes) {
            const before = held.get(write.id);
            revs = nextRev(revs, held.values());
            const queued: Queued = { ...mergedPending(before, write, queuedAtMs, revs), seq: before?.seq ?? ++last };
            store('outbox').put(queued);
            held.set(write.id, queued);
            stored.push(unqueued(queued));
          }
          store('meta').put(revs, REV_KEY);
        });
        return () => stored;
      }),
    removePending: (id, rev, confirmed) =>
      transact(db, ['outbox', 'meta'], 'readwrite', (store) => {
        let removed = false;
        if (confirmed) {
          read(store('meta').get(CONFIRMED_KEY) as IDBRequest<Confirmed | undefined>, (held) => {
            store('meta').put(newerConfirmed(held, confirmed), CONFIRMED_KEY);
          });
        }
        read(store('outbox').get(id) as IDBRequest<Queued | undefined>, (held) => {
          if (held?.rev !== rev) return;
          store('outbox').delete(id);
          removed = true;
        });
        return () => removed;
      }),
    confirmed: () =>
      transact(db, ['meta'], 'readonly', (store) => {
        const held = store('meta').get(CONFIRMED_KEY) as IDBRequest<Confirmed | undefined>;
        return () => held.result ?? null;
      }),
    refuse: (write) =>
      transact(db, ['outbox', 'refused'], 'readwrite', (store) => {
        read(store('outbox').get(write.id) as IDBRequest<Queued | undefined>, (held) => {
          if (held?.rev === write.rev) store('outbox').delete(write.id);
          store('refused').add(write);
        });
        return () => undefined;
      }),
    refused: () =>
      transact(db, ['refused'], 'readonly', (store) => {
        const all = store('refused').getAll() as IDBRequest<RefusedWrite[]>;
        return () => all.result;
      }),
  };
}

/** For a database that is there but did not open: its copy stays on disk, so an erase must not report success. */
function unopenedStore(): LocalStore {
  const store = memoryStore();
  return {
    ...store,
    async clearReplica() {
      await store.clearReplica();
      throw new Error('the database did not open: its copy was not erased');
    },
  };
}

/** IndexedDB, or memory where the browser has none or does not open it (an old private mode). */
export async function openLocalStore(): Promise<LocalStore> {
  if (typeof indexedDB === 'undefined') return memoryStore();
  try {
    return await openIdbStore();
  } catch {
    return unopenedStore();
  }
}
