import { isDeepStrictEqual } from 'node:util';

import { ApiError, type ApiClient } from '../api/client';
import type { ChangesPage, PulledRecord, WebWrite, WireRecord, WriteReply } from '../api/types';
import { memoryStore, type LocalStore, type NewPendingWrite } from './localStore';
import { Outbox, toWebWrite, type BroadcastChannelLike } from './outbox';
import { Replica } from './replica';

const DB = 'a'.repeat(32);
const SESSION = '51'.padEnd(32, '0');
const EXERCISE = '5c'.padEnd(32, '0');

const offline = () => new ApiError(0, 'offline', 'the server did not answer');

/**
 * A server with the rules of `POST /records` the outbox meets: a batch stored all or nothing, `stale` on another base,
 * and the repeated write (equal kind, hidden and data: the stored version back, nothing written), checked first.
 */
class FakeServer {
  readonly stored = new Map<string, PulledRecord>();
  /** Every call fails without an answer while it is true. */
  down = false;
  /**
   * Taken one per call: an error to answer with, `lose-reply` to store the batch and give no answer, or `none` for a
   * call answered by the rules.
   */
  readonly faults: (ApiError | 'lose-reply' | 'none')[] = [];
  private last = 0;
  private held: Promise<void> | null = null;

  readonly writeRecords = vi.fn(async (writes: WebWrite[]): Promise<WriteReply> => {
    const sent = structuredClone(writes);
    const held = this.held;
    this.held = null;
    if (held !== null) await held;
    if (this.down) throw offline();
    const fault = this.faults.shift();
    if (fault instanceof ApiError) throw fault;
    const records = this.write(sent);
    if (fault === 'lose-reply') throw offline();
    return structuredClone({ records, db_id: DB });
  });

  readonly changes = vi.fn(async (since: number): Promise<ChangesPage> => {
    if (this.down) throw offline();
    const records = [...this.stored.values()].filter((r) => r.change_no > since);
    records.sort((a, b) => a.change_no - b.change_no);
    return structuredClone({ records, next: Math.max(since, this.last), more: false, db_id: DB });
  });

  readonly api = { writeRecords: this.writeRecords, changes: this.changes } as unknown as ApiClient;

  /** The next call waits for the returned function. */
  hold(): () => void {
    let release!: () => void;
    this.held = new Promise((resolve) => (release = resolve));
    return release;
  }

  /** A change of the board's, pushed. */
  board(record: WireRecord): PulledRecord {
    const version = { ...structuredClone(record), change_no: ++this.last };
    this.stored.set(record.id, version);
    return version;
  }

  sentIds(): string[][] {
    return this.writeRecords.mock.calls.map(([writes]) => writes.map((w) => w.id));
  }

  private write(writes: WebWrite[]): PulledRecord[] {
    // Refused for good, as a new set's bad numbers.
    const bad = writes.findIndex((w) => w.data.reps === 999);
    if (bad >= 0) throw new ApiError(422, 'invalid_record', 'bad_set', bad);
    const repeated = writes.map((w, index) => {
      const version = this.stored.get(w.id);
      if (version?.kind === w.kind && version.hidden === w.hidden && isDeepStrictEqual(version.data, w.data)) {
        return version;
      }
      if ((version?.change_no ?? 0) !== w.base_change_no) throw new ApiError(409, 'stale', 'stale', index);
      return undefined;
    });
    return writes.map(
      ({ id, kind, hidden, data }, index) =>
        repeated[index] ??
        this.board({ id, kind, hidden, data, changed_at_ms: 9000, approx: false, writer: 'e'.repeat(32) }),
    );
  }
}

/** Channels that reach each other, as `BroadcastChannel`s of one name in two tabs do: never the sender. */
function channels(count: number): BroadcastChannelLike[] {
  const listeners = Array.from({ length: count }, () => new Set<() => void>());
  return listeners.map((own) => ({
    postMessage: () => {
      for (const other of listeners) if (other !== own) for (const listener of other) queueMicrotask(listener);
    },
    addEventListener: (_type, listener) => void own.add(listener),
    close: () => own.clear(),
  }));
}

async function open(server: FakeServer, { store = memoryStore(), channel = channels(1)[0]! } = {}) {
  const replica = new Replica(server.api, { store });
  await replica.load('alex', null);
  const outbox = new Outbox({ store, api: server.api, replica, channel, now: () => 1000 });
  await settle();
  return { store, replica, outbox };
}

const settle = () => vi.advanceTimersByTimeAsync(0);

function set(id: string, reps = 8): NewPendingWrite {
  return {
    id,
    kind: 'set',
    patch: { session_id: SESSION, exercise_id: EXERCISE, set_no: 1, weight_g: 60000, reps, logged_at_ms: 900 },
  };
}

beforeEach(() => {
  vi.useFakeTimers();
});

afterEach(() => {
  vi.useRealTimers();
});

test('enqueue resolves after the store has it', async () => {
  const server = new FakeServer();
  const store = memoryStore();
  let release!: () => void;
  const gate = new Promise<void>((resolve) => (release = resolve));
  const merging: LocalStore = {
    ...store,
    mergePending: async (writes, at) => {
      await gate;
      return store.mergePending(writes, at);
    },
  };
  const { outbox, replica } = await open(server, { store: merging });
  const answer = server.hold();
  let stored = false;
  const enqueued = outbox.enqueue([set('s1')]).then(() => (stored = true));
  await settle();
  expect(stored).toBe(false);
  expect(outbox.pending()).toEqual([]);
  expect(replica.snapshot().sets).toEqual([]);
  expect(server.writeRecords).not.toHaveBeenCalled();
  release();
  await enqueued;
  expect(await store.outbox()).toEqual([{ ...set('s1'), rev: 1, queuedAtMs: 1000 }]);
  // Sent at once.
  await settle();
  expect(server.sentIds()).toEqual([['s1']]);
  answer();
  await outbox.flush();
  expect(await store.outbox()).toEqual([]);
});

test('an enqueue the store does not take rejects and shows nothing', async () => {
  const server = new FakeServer();
  const store: LocalStore = {
    ...memoryStore(),
    mergePending: () => Promise.reject(new Error('the database is closed')),
  };
  const { outbox, replica } = await open(server, { store });
  await expect(outbox.enqueue([set('s1')])).rejects.toThrow('closed');
  expect(outbox.pending()).toEqual([]);
  expect(outbox.state().waiting).toBe(0);
  expect(replica.snapshot().sets).toEqual([]);
  expect(server.writeRecords).not.toHaveBeenCalled();
});

test('ready once the first read of the store is in the snapshot, or failed', async () => {
  const server = new FakeServer();
  server.down = true;
  const store = memoryStore();
  await store.mergePending([set('s1')], 500);
  const replica = new Replica(server.api, { store });
  const outbox = new Outbox({ store, api: server.api, replica, channel: channels(1)[0]!, now: () => 1000 });
  expect(outbox.state().ready).toBe(false);
  expect(replica.snapshot().sets).toEqual([]);
  await settle();
  expect(outbox.state()).toMatchObject({ ready: true, waiting: 1 });
  expect(replica.snapshot().sets.map((s) => s.id)).toEqual(['s1']);

  const broken = memoryStore();
  vi.spyOn(broken, 'outbox').mockRejectedValue(new Error('closed'));
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  const failed = new Outbox({ store: broken, api: server.api, replica, channel: channels(1)[0]!, now: () => 1000 });
  await settle();
  expect(failed.state().ready).toBe(true);
  expect(warn).toHaveBeenCalled();
  warn.mockRestore();
});

test('pending writes show in the snapshot', async () => {
  const server = new FakeServer();
  server.board({
    id: SESSION,
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' },
  });
  const { outbox, replica } = await open(server);
  server.down = true;
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }, set('s1')]);
  await settle();
  const { sessions, sets } = replica.snapshot();
  expect(sessions.map((s) => [s.variant, s.day, s.changeNo])).toEqual([[2, '2026-12-26', 1]]);
  expect(sets.map((s) => [s.id, s.weightG, s.reps, s.changeNo])).toEqual([['s1', 60000, 8, 0]]);
  expect(outbox.state()).toEqual({ waiting: 2, refused: 0, durable: false, sending: false, ready: true });
});

test('toWebWrite patches over the held record', () => {
  const held: PulledRecord = {
    id: SESSION,
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: 'r', variant: 1, started_at_ms: 800, day: '2026-12-26', other: 'kept' },
    change_no: 7,
  };
  const pending = { id: SESSION, kind: 'session' as const, rev: 1, queuedAtMs: 1000 };
  expect(toWebWrite({ ...pending, patch: { variant: 2 } }, held)).toEqual({
    id: SESSION,
    kind: 'session',
    hidden: false,
    data: { ...held.data, variant: 2 },
    base_change_no: 7,
  });
  // A hide alone sends the stored data untouched.
  expect(toWebWrite({ ...pending, patch: {}, hidden: true }, held)).toEqual({
    id: SESSION,
    kind: 'session',
    hidden: true,
    data: held.data,
    base_change_no: 7,
  });
  expect(toWebWrite({ ...set('s1'), rev: 1, queuedAtMs: 1000 }, undefined)).toEqual({
    id: 's1',
    kind: 'set',
    hidden: false,
    data: set('s1').patch,
    base_change_no: 0,
  });
});

test('merge keeps one entry per id', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  server.down = true;
  await outbox.enqueue([set('s0'), { id: SESSION, kind: 'session', patch: { routine_id: null, variant: 1 } }]);
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { rest: { set_id: 's0', ends_at_ms: 5000 } } }]);
  const session = {
    id: SESSION,
    kind: 'session',
    patch: { routine_id: null, variant: 1, rest: { set_id: 's0', ends_at_ms: 5000 } },
    // Revs come from the store's count: s0 had 1, the session 2, its merge 3.
    rev: 3,
    queuedAtMs: 1000,
  };
  expect(await store.outbox()).toEqual([{ ...set('s0'), rev: 1, queuedAtMs: 1000 }, session]);
  expect(outbox.pending()).toEqual(await store.outbox());
});

test('a newer rev survives the reply to the older', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  const release = server.hold();
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 1 } }]);
  await settle();
  // Sent, the reply not in yet.
  expect(server.writeRecords).toHaveBeenCalledTimes(1);
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }]);
  release();
  await outbox.flush();
  // The reply to rev 1 left rev 2 waiting, and it went next.
  expect(server.writeRecords.mock.calls.map(([w]) => w[0]?.data)).toEqual([{ variant: 1 }, { variant: 2 }]);
  expect(server.stored.get(SESSION)?.data).toEqual({ variant: 2 });
  expect(await store.outbox()).toEqual([]);
});

test('a resend after a lost reply leaves the outbox empty', async () => {
  const server = new FakeServer();
  const { outbox, store, replica } = await open(server);
  server.faults.push('lose-reply');
  await outbox.enqueue([set('s1')]);
  await settle();
  expect(server.stored.size).toBe(1);
  expect(await store.outbox()).toHaveLength(1);
  await vi.advanceTimersByTimeAsync(2000);
  expect(server.writeRecords).toHaveBeenCalledTimes(2);
  // Confirmed as a repeated write: one record, stored once.
  expect([...server.stored.values()].map((r) => [r.id, r.change_no])).toEqual([['s1', 1]]);
  expect(await store.outbox()).toEqual([]);
  expect(await store.refused()).toEqual([]);
  expect(replica.snapshot().sets.map((s) => [s.id, s.changeNo])).toEqual([['s1', 1]]);
});

test('offline backs off 2, 4, 8, 16, 30 s', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  // A server failure counts as no answer.
  server.faults.push(new ApiError(500, 'internal', 'failed'));
  await outbox.enqueue([set('s1')]);
  await settle();
  server.down = true;
  const calls = () => server.writeRecords.mock.calls.length;
  expect(calls()).toBe(1);
  const expected = [2000, 4000, 8000, 16000, 30000, 30000];
  for (const [index, wait] of expected.entries()) {
    await vi.advanceTimersByTimeAsync(wait - 1);
    expect(calls()).toBe(index + 1);
    await vi.advanceTimersByTimeAsync(1);
    expect(calls()).toBe(index + 2);
  }
  server.down = false;
  await vi.advanceTimersByTimeAsync(30000);
  expect(await store.outbox()).toEqual([]);
  await vi.advanceTimersByTimeAsync(120000);
  expect(calls()).toBe(expected.length + 2);
});

test('409 refreshes and sends again once', async () => {
  const server = new FakeServer();
  const session = {
    id: SESSION,
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' },
  };
  server.board(session);
  const { outbox, store, replica } = await open(server);
  // The board changes the session after this tab pulled it.
  server.board({ ...session, data: { ...session.data, rest: { set_id: 's0', ends_at_ms: 5000 } } });
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }]);
  await outbox.flush();
  expect(server.writeRecords.mock.calls.map(([w]) => w[0]?.base_change_no)).toEqual([1, 2]);
  // Written over field by field, not refused.
  expect(server.stored.get(SESSION)?.data).toEqual({ ...session.data, variant: 2, rest: { set_id: 's0', ends_at_ms: 5000 } });
  expect(replica.snapshot().sessions[0]?.variant).toBe(2);
  expect(await store.outbox()).toEqual([]);

  // Stale again at once: the next try waits for the backoff.
  server.faults.push(new ApiError(409, 'stale', 'stale', 0), new ApiError(409, 'stale', 'stale', 0));
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 3 } }]);
  await settle();
  expect(server.writeRecords).toHaveBeenCalledTimes(4);
  await vi.advanceTimersByTimeAsync(1999);
  expect(server.writeRecords).toHaveBeenCalledTimes(4);
  await vi.advanceTimersByTimeAsync(1);
  expect(server.stored.get(SESSION)?.data.variant).toBe(3);
});

test('422 at index 1 refuses that one and sends the rest', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  await outbox.enqueue([set('a'), set('b', 999), set('c')]);
  await outbox.flush();
  expect(server.sentIds()).toEqual([['a', 'b', 'c'], ['a'], ['c']]);
  expect([...server.stored.keys()]).toEqual(['a', 'c']);
  expect(await store.outbox()).toEqual([]);
  expect(await store.refused()).toEqual([
    { ...set('b', 999), rev: 2, queuedAtMs: 1000, error: 'invalid_record', detail: 'bad_set', refusedAtMs: 1000 },
  ]);
  expect(outbox.state()).toEqual({ waiting: 0, refused: 1, durable: false, sending: false, ready: true });
});

test('a 413 on the entries before a 422 halves those', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  server.faults.push('none', new ApiError(413, 'batch_too_large', 'too large'));
  await outbox.enqueue([set('a'), set('b'), set('c', 999), set('d'), set('e')]);
  await settle();
  expect(server.sentIds()).toEqual([['a', 'b', 'c', 'd', 'e'], ['a', 'b'], ['a'], ['b'], ['d'], ['e']]);
  expect((await store.refused()).map((w) => w.id)).toEqual(['c']);
  expect(await store.outbox()).toEqual([]);
});

test('413 halves the batch', async () => {
  const server = new FakeServer();
  const { outbox } = await open(server);
  server.faults.push(new ApiError(413, 'batch_too_large', 'too large'));
  await outbox.enqueue(['a', 'b', 'c', 'd'].map((id) => set(id)));
  await outbox.flush();
  expect(server.sentIds()).toEqual([['a', 'b', 'c', 'd'], ['a', 'b'], ['c', 'd']]);
  expect(server.stored.size).toBe(4);
});

test('batches of at most 100 go in queue order', async () => {
  const server = new FakeServer();
  const { outbox } = await open(server);
  server.down = true;
  const ids = Array.from({ length: 150 }, (_, i) => `s${i}`);
  await outbox.enqueue(ids.map((id) => set(id)));
  server.down = false;
  server.writeRecords.mockClear();
  await outbox.flush();
  expect(server.sentIds()).toEqual([ids.slice(0, 100), ids.slice(100)]);
});

test('outbox survives a new Outbox on the same store', async () => {
  const server = new FakeServer();
  const store = memoryStore();
  const first = await open(server, { store });
  server.down = true;
  await first.outbox.enqueue([set('s1')]);
  // The tab is closed; another opens on the same store.
  first.outbox.pause();
  server.down = false;
  const { outbox, replica } = await open(server, { store });
  expect(outbox.pending()).toEqual([{ ...set('s1'), rev: 1, queuedAtMs: 1000 }]);
  expect(replica.snapshot().sets.map((s) => s.id)).toEqual(['s1']);
  expect(server.stored.size).toBe(0);
  await outbox.flush();
  expect(server.stored.size).toBe(1);
  expect(await store.outbox()).toEqual([]);
  expect(outbox.state().waiting).toBe(0);
});

test('two outboxes sending one entry store it once', async () => {
  const server = new FakeServer();
  const store = memoryStore();
  const [one, two] = channels(2);
  const a = await open(server, { store, channel: one! });
  const b = await open(server, { store, channel: two! });
  server.down = true;
  await a.outbox.enqueue([set('s1')]);
  await settle();
  // The other tab is told and reads the store again.
  expect(b.outbox.pending().map((w) => w.id)).toEqual(['s1']);
  expect(b.replica.snapshot().sets.map((s) => s.id)).toEqual(['s1']);
  server.down = false;
  server.writeRecords.mockClear();
  // Tab a sends first; tab b's send lands while a waits for its reply.
  const release = server.hold();
  const sendingA = a.outbox.flush();
  await settle();
  await b.outbox.flush();
  release();
  await sendingA;
  await settle();
  expect(server.sentIds()).toEqual([['s1'], ['s1']]);
  expect([...server.stored.values()].map((r) => [r.id, r.change_no])).toEqual([['s1', 1]]);
  expect(await store.outbox()).toEqual([]);
  expect(a.outbox.pending()).toEqual([]);
  expect(b.outbox.pending()).toEqual([]);
  expect(a.replica.snapshot().sets.map((s) => s.changeNo)).toEqual([1]);
});

test('401 waits for the next flush', async () => {
  const server = new FakeServer();
  const { outbox, store } = await open(server);
  server.faults.push(new ApiError(401, 'unauthorized', 'no session'));
  await outbox.enqueue([set('s1')]);
  await settle();
  await vi.advanceTimersByTimeAsync(120000);
  expect(server.writeRecords).toHaveBeenCalledTimes(1);
  expect(await store.outbox()).toHaveLength(1);
  await outbox.flush();
  expect(server.writeRecords).toHaveBeenCalledTimes(2);
  expect(await store.outbox()).toEqual([]);
});

test('a flush asked for during one runs once more after it', async () => {
  const server = new FakeServer();
  const { outbox } = await open(server);
  server.down = true;
  await outbox.enqueue([set('s1')]);
  await settle();
  server.writeRecords.mockClear();
  const release = server.hold();
  const first = outbox.flush();
  await settle();
  expect(outbox.state().sending).toBe(true);
  const second = outbox.flush();
  const third = outbox.flush();
  release();
  await Promise.all([first, second, third]);
  // The send under way failed; one more ran after it, not one per call.
  expect(server.writeRecords).toHaveBeenCalledTimes(2);
  expect(outbox.state().sending).toBe(false);
});

test('pause stops the retries until the next flush', async () => {
  const server = new FakeServer();
  const { outbox } = await open(server);
  server.down = true;
  await outbox.enqueue([set('s1')]);
  await settle();
  outbox.pause();
  await vi.advanceTimersByTimeAsync(120000);
  expect(server.writeRecords).toHaveBeenCalledTimes(1);
});

test('the first enqueue to a durable store asks the browser to keep it', async () => {
  const persist = vi.fn(() => Promise.resolve(true));
  Object.defineProperty(navigator, 'storage', { value: { persist }, configurable: true });
  try {
    const server = new FakeServer();
    const memory = await open(server);
    await memory.outbox.enqueue([set('m1')]);
    expect(persist).not.toHaveBeenCalled();
    const { outbox } = await open(server, { store: { ...memoryStore(), durable: true } });
    expect(outbox.state().durable).toBe(true);
    await outbox.enqueue([set('s1')]);
    await outbox.enqueue([set('s2')]);
    expect(persist).toHaveBeenCalledTimes(1);
  } finally {
    Reflect.deleteProperty(navigator, 'storage');
  }
});

test('over plain HTTP, with no navigator.storage, a durable store queues, keeps and sends as ever (F06)', async () => {
  // jsdom has none, as a browser over plain HTTP: made sure of here.
  expect('storage' in navigator).toBe(false);
  const server = new FakeServer();
  const { outbox } = await open(server, { store: { ...memoryStore(), durable: true } });
  server.down = true;
  await outbox.enqueue([set('s1')]);
  await settle();
  expect(outbox.state()).toMatchObject({ waiting: 1, durable: true });
  server.down = false;
  await outbox.flush();
  await settle();
  expect(outbox.state().waiting).toBe(0);
});

test('a stale reply sends what is queued now, never an older patch over a newer confirmed one', async () => {
  const server = new FakeServer();
  server.board({
    id: SESSION,
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' },
  });
  const store = memoryStore();
  const [one, two] = channels(2);
  const a = await open(server, { store, channel: one! });
  const b = await open(server, { store, channel: two! });
  server.down = true;
  await a.outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }]);
  await settle();
  server.down = false;
  server.writeRecords.mockClear();
  // Tab a sends rev 1; before its answer, tab b merges rev 2 and has it confirmed.
  const release = server.hold();
  const sendingA = a.outbox.flush();
  await settle();
  await b.outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 3 } }]);
  await b.outbox.flush();
  expect(server.stored.get(SESSION)?.data.variant).toBe(3);
  // Tab a is answered stale, refreshes, and finds nothing of it left to send.
  release();
  await sendingA;
  await settle();
  expect(server.writeRecords.mock.calls.map(([w]) => w[0]?.data.variant)).toEqual([2, 3]);
  expect(server.stored.get(SESSION)?.data.variant).toBe(3);
  expect(await store.outbox()).toEqual([]);
});

test('a stale reply sends the newer rev merged meanwhile', async () => {
  const server = new FakeServer();
  const session = {
    id: SESSION,
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' },
  };
  server.board(session);
  const { outbox, store } = await open(server);
  server.board({ ...session, data: { ...session.data, day: '2026-12-25' } });
  const release = server.hold();
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }]);
  await settle();
  await outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 3 } }]);
  release();
  await outbox.flush();
  // The resend after the refresh is rev 2, over the board's change.
  expect(server.writeRecords.mock.calls.map(([w]) => [w[0]?.base_change_no, w[0]?.data.variant])).toEqual([
    [1, 2],
    [2, 3],
  ]);
  expect(server.stored.get(SESSION)?.data).toEqual({ ...session.data, day: '2026-12-25', variant: 3 });
  expect(await store.outbox()).toEqual([]);
});

test('a store that cannot be read is said on the console and tried again', async () => {
  const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
  try {
    const server = new FakeServer();
    const store = memoryStore();
    let broken = true;
    const failing: LocalStore = {
      ...store,
      outbox: () => (broken ? Promise.reject(new TypeError('closed')) : store.outbox()),
    };
    const { outbox } = await open(server, { store: failing });
    warn.mockClear();
    await store.mergePending([set('s1')], 1000);
    await outbox.flush();
    expect(warn).toHaveBeenCalledWith(expect.any(String), expect.any(TypeError));
    broken = false;
    await vi.advanceTimersByTimeAsync(2000);
    expect(server.stored.size).toBe(1);
    // An answer of the server's is not a fault of the app's.
    warn.mockClear();
    server.down = true;
    await outbox.enqueue([set('s2')]);
    await settle();
    expect(warn).not.toHaveBeenCalled();
  } finally {
    warn.mockRestore();
  }
});

test('a late reply to an older rev leaves a newer write of the record waiting', async () => {
  const server = new FakeServer();
  const store = memoryStore();
  const [one, two] = channels(2);
  const a = await open(server, { store, channel: one! });
  const b = await open(server, { store, channel: two! });
  const start = { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' };
  server.down = true;
  await a.outbox.enqueue([{ id: SESSION, kind: 'session', patch: start }]);
  await settle();
  server.down = false;
  server.writeRecords.mockClear();
  // Tab a sends the first write; its reply is slow.
  const release = server.hold();
  const sendingA = a.outbox.flush();
  await settle();
  // Tab b sends the same, has it confirmed, then writes the record again without an answer.
  await b.outbox.flush();
  server.faults.push(offline());
  await b.outbox.enqueue([{ id: SESSION, kind: 'session', patch: { variant: 2 } }]);
  await settle();
  expect((await store.outbox()).map((w) => w.patch)).toEqual([{ variant: 2 }]);
  // Tab a's reply comes in: it confirms the first write only.
  release();
  await sendingA;
  await settle();
  expect(server.stored.get(SESSION)?.data).toEqual({ ...start, variant: 2 });
  expect(await store.outbox()).toEqual([]);
});

test('a flush under way at a log-out sends no further batch', async () => {
  const server = new FakeServer();
  const { store, replica, outbox } = await open(server);
  const release = server.hold();
  await outbox.enqueue(Array.from({ length: 101 }, (_, i) => set(String(i).padStart(32, '0'))));
  await settle();
  void replica.clear();
  outbox.pause();
  release();
  await settle();
  expect(server.writeRecords).toHaveBeenCalledTimes(1);
  // What was not sent still waits.
  expect(await store.outbox()).toHaveLength(1);
});

test('a stale reply after a log-out pulls and caches nothing', async () => {
  const server = new FakeServer();
  const { store, replica, outbox } = await open(server);
  const release = server.hold();
  server.faults.push(new ApiError(409, 'stale', 'stale', 0));
  await outbox.enqueue([set('1'.padStart(32, '0'))]);
  await settle();
  const pulls = server.changes.mock.calls.length;
  void replica.clear();
  outbox.pause();
  release();
  await settle();
  expect(server.changes).toHaveBeenCalledTimes(pulls);
  expect(server.writeRecords).toHaveBeenCalledTimes(1);
  expect(await store.loadReplica()).toEqual({ records: [], meta: null });
  expect(await store.outbox()).toHaveLength(1);
});

test('the confirmed change number is shared by two tabs', async () => {
  const server = new FakeServer();
  const store = memoryStore();
  const [one, two] = channels(2);
  const a = await open(server, { store, channel: one! });
  const b = await open(server, { store, channel: two! });
  expect(await a.outbox.confirmedChangeNo()).toBe(0);
  server.down = true;
  await b.outbox.enqueue([set('s1')]);
  await settle();
  server.down = false;
  // Tab a sends tab b's write.
  await a.outbox.flush();
  await settle();
  expect(await a.outbox.confirmedChangeNo()).toBe(1);
  expect(await b.outbox.confirmedChangeNo()).toBe(1);
  expect(b.outbox.confirmedSeen()).toBe(1);
  // Reset on another database: a number of the old one says nothing of the new.
  await store.removePending('none', 1, { dbId: 'f'.repeat(32), changeNo: 40 });
  expect(await b.outbox.confirmedChangeNo()).toBe(0);
});
