/**
 * What every `LocalStore` must do. Run on the in-memory store in Vitest and on the IndexedDB store in a browser, so it
 * takes `test` and `expect` from its caller and imports nothing that runs.
 */
import type { PulledRecord } from '../api/types';
import type { LocalStore, PendingWrite, RefusedWrite, ReplicaMeta } from './localStore';

export type TestFn = (name: string, body: () => Promise<void>) => void;
export type ExpectFn = (actual: unknown) => { toEqual(expected: unknown): void; toBe(expected: unknown): void };

function record(id: string, changeNo: number): PulledRecord {
  return {
    id,
    kind: 'weight_chip',
    changed_at_ms: changeNo,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { weight_g: 1000, count: changeNo },
    change_no: changeNo,
  };
}

function meta(cursor: number, dbId = 'a'): ReplicaMeta {
  return { cursor, dbId, serverOffsetMs: -1500, username: 'alex' };
}

function pending(id: string, rev = 1, queuedAtMs = 1000): PendingWrite {
  return { id, kind: 'set', patch: { reps: rev }, rev, queuedAtMs };
}

function refusal(write: PendingWrite): RefusedWrite {
  return { ...write, error: 'invalid_record', detail: 'bad_set', refusedAtMs: 5000 };
}

const byId = (records: PulledRecord[]) => [...records].sort((a, b) => a.id.localeCompare(b.id));

/** `make` gives a new, empty store each time. */
export function runLocalStoreSuite(make: () => Promise<LocalStore>, { test, expect }: { test: TestFn; expect: ExpectFn }): void {
  test('a new store is empty', async () => {
    const store = await make();
    expect(typeof store.durable).toBe('boolean');
    expect(await store.loadReplica()).toEqual({ records: [], meta: null });
    expect(await store.outbox()).toEqual([]);
    expect(await store.refused()).toEqual([]);
  });

  test('savePage keeps the records by id, with the last meta', async () => {
    const store = await make();
    await store.savePage([record('1', 1), record('2', 2)], meta(2));
    await store.savePage([record('1', 3)], meta(3));
    const held = await store.loadReplica();
    expect(byId(held.records)).toEqual([record('1', 3), record('2', 2)]);
    expect(held.meta).toEqual(meta(3));
    await store.savePage([], { ...meta(3), serverOffsetMs: null });
    expect((await store.loadReplica()).meta).toEqual({ ...meta(3), serverOffsetMs: null });
  });

  test('a page of another database replaces the records', async () => {
    const store = await make();
    await store.savePage([record('1', 1), record('2', 2)], meta(2));
    await store.savePage([record('3', 1)], meta(1, 'b'));
    expect(await store.loadReplica()).toEqual({ records: [record('3', 1)], meta: meta(1, 'b') });
  });

  test('outbox keeps queue order', async () => {
    const store = await make();
    // Ids and times that would sort another way.
    await store.putPending(pending('c', 1, 3000));
    await store.putPending(pending('a', 1, 3000));
    await store.putPending({ ...pending('b', 1, 2000), kind: 'session', hidden: true });
    // A newer write to a waiting record keeps its place.
    await store.putPending(pending('c', 2, 3000));
    expect(await store.outbox()).toEqual([
      pending('c', 2, 3000),
      pending('a', 1, 3000),
      { ...pending('b', 1, 2000), kind: 'session', hidden: true },
    ]);
  });

  test('removePending only with the same rev', async () => {
    const store = await make();
    await store.putPending(pending('a', 2));
    expect(await store.removePending('a', 1)).toBe(false);
    expect(await store.removePending('missing', 1)).toBe(false);
    expect(await store.outbox()).toEqual([pending('a', 2)]);
    expect(await store.removePending('a', 2)).toBe(true);
    expect(await store.outbox()).toEqual([]);
  });

  test('refuse moves a write', async () => {
    const store = await make();
    await store.putPending(pending('a'));
    await store.putPending(pending('b'));
    await store.refuse(refusal(pending('b')));
    await store.refuse(refusal(pending('a')));
    expect(await store.outbox()).toEqual([]);
    expect(await store.refused()).toEqual([refusal(pending('b')), refusal(pending('a'))]);
  });

  test('refusing an older rev keeps the newer write waiting', async () => {
    const store = await make();
    await store.putPending(pending('a', 2));
    await store.refuse(refusal(pending('a', 1)));
    expect(await store.outbox()).toEqual([pending('a', 2)]);
    expect(await store.refused()).toEqual([refusal(pending('a', 1))]);
  });

  test('clearReplica keeps the outbox and refused', async () => {
    const store = await make();
    await store.savePage([record('1', 1)], meta(1));
    await store.putPending(pending('a'));
    await store.putPending(pending('b'));
    await store.refuse(refusal(pending('b')));
    await store.clearReplica();
    expect(await store.loadReplica()).toEqual({ records: [], meta: null });
    expect(await store.outbox()).toEqual([pending('a')]);
    expect(await store.refused()).toEqual([refusal(pending('b'))]);
  });
}
