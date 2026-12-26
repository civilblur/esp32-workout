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
}

export interface PendingWrite {
  id: string;
  kind: 'set' | 'session';
  patch: Record<string, unknown>;
  hidden?: boolean;
  rev: number;
  queuedAtMs: number;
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
  /** A page of another database than the cached one replaces the records. */
  savePage(records: PulledRecord[], meta: ReplicaMeta): Promise<void>;
  /** The records and the meta only: the outbox and the refused writes stay (P1). */
  clearReplica(): Promise<void>;
  /** In queue order: a newer write to a waiting record keeps its place. */
  outbox(): Promise<PendingWrite[]>;
  putPending(write: PendingWrite): Promise<void>;
  /** Only while the waiting write is still that `rev`; true when it was taken out. */
  removePending(id: string, rev: number): Promise<boolean>;
  /** Into the refused writes and out of the outbox, where a newer `rev` of the record stays waiting. */
  refuse(write: RefusedWrite): Promise<void>;
  refused(): Promise<RefusedWrite[]>;
}

export function memoryStore(): LocalStore {
  const records = new Map<string, PulledRecord>();
  let held: ReplicaMeta | null = null;
  // A Map keeps the order of first insertion: the queue order.
  const waiting = new Map<string, PendingWrite>();
  const refusals: RefusedWrite[] = [];
  // Copies in and out, as IndexedDB gives.
  const copy = <T>(value: T): T => structuredClone(value);

  return {
    durable: false,
    async loadReplica() {
      return copy({ records: [...records.values()], meta: held });
    },
    async savePage(page, meta) {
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
    async removePending(id, rev) {
      return waiting.get(id)?.rev === rev && waiting.delete(id);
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
    request.onupgradeneeded = () => {
      const db = request.result;
      db.createObjectStore('records', { keyPath: 'id' });
      db.createObjectStore('meta');
      db.createObjectStore('outbox', { keyPath: 'id' });
      db.createObjectStore('refused', { autoIncrement: true });
    };
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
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

  return {
    durable: true,
    loadReplica: () =>
      transact(db, ['records', 'meta'], 'readonly', (store) => {
        const records = store('records').getAll() as IDBRequest<PulledRecord[]>;
        const meta = store('meta').get(META_KEY) as IDBRequest<ReplicaMeta | undefined>;
        return () => ({ records: records.result, meta: meta.result ?? null });
      }),
    savePage: (page, meta) =>
      transact(db, ['records', 'meta'], 'readwrite', (store) => {
        read(store('meta').get(META_KEY) as IDBRequest<ReplicaMeta | undefined>, (held) => {
          if (held !== undefined && held.dbId !== meta.dbId) store('records').clear();
          for (const record of page) store('records').put(record);
          store('meta').put(meta, META_KEY);
        });
        return () => undefined;
      }),
    clearReplica: () =>
      transact(db, ['records', 'meta'], 'readwrite', (store) => {
        store('records').clear();
        store('meta').clear();
        return () => undefined;
      }),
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
    removePending: (id, rev) =>
      transact(db, ['outbox'], 'readwrite', (store) => {
        let removed = false;
        read(store('outbox').get(id) as IDBRequest<Queued | undefined>, (held) => {
          if (held?.rev !== rev) return;
          store('outbox').delete(id);
          removed = true;
        });
        return () => removed;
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

/** IndexedDB, or memory where the browser has none or does not open it (an old private mode). */
export async function openLocalStore(): Promise<LocalStore> {
  if (typeof indexedDB === 'undefined') return memoryStore();
  try {
    return await openIdbStore();
  } catch {
    return memoryStore();
  }
}
