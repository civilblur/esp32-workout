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
  return { cursor, dbId, serverOffsetMs: -1500, username: 'alex', sessionExpiresAtMs: 7000 };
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
    await store.savePage([record('1', 1), record('2', 2)], meta(2), 0);
    await store.savePage([record('1', 3)], meta(3), 2);
    const held = await store.loadReplica();
    expect(byId(held.records)).toEqual([record('1', 3), record('2', 2)]);
    expect(held.meta).toEqual(meta(3));
    await store.savePage([], { ...meta(3), serverOffsetMs: null }, 3);
    expect((await store.loadReplica()).meta).toEqual({ ...meta(3), serverOffsetMs: null });
  });

  test('a first page of another database replaces the records', async () => {
    const store = await make();
    await store.savePage([record('1', 1), record('2', 2)], meta(2), 0);
    await store.savePage([record('3', 1)], meta(1, 'b'), 0);
    expect(await store.loadReplica()).toEqual({ records: [record('3', 1)], meta: meta(1, 'b') });
  });

  test('a page after a clear is not cached', async () => {
    const store = await make();
    await store.savePage([record('1', 1)], meta(1), 0);
    await store.clearReplica();
    await store.savePage([record('2', 2)], meta(2), 1);
    expect(await store.loadReplica()).toEqual({ records: [], meta: null });
  });

  test('a page whose start is past the held cursor is not cached', async () => {
    const store = await make();
    await store.savePage([record('1', 1)], meta(1), 0);
    await store.savePage([record('3', 3)], meta(3), 2);
    expect(await store.loadReplica()).toEqual({ records: [record('1', 1)], meta: meta(1) });
  });

  test('a later page of the old database is not cached over the new one', async () => {
    const store = await make();
    await store.savePage([record('1', 5)], meta(5), 0);
    await store.savePage([record('2', 1)], meta(1, 'b'), 0);
    await store.savePage([record('3', 6)], meta(6), 1);
    expect(await store.loadReplica()).toEqual({ records: [record('2', 1)], meta: meta(1, 'b') });
  });

  test('a stale page written late takes the cursor back with it', async () => {
    const store = await make();
    await store.savePage([record('1', 50)], meta(50), 0);
    await store.savePage([record('2', 90)], meta(100), 50);
    // Another tab's page, asked for before '2' last changed.
    await store.savePage([record('2', 60)], meta(80), 50);
    // The change at 90 is past the cursor again, so it is pulled again.
    expect((await store.loadReplica()).meta).toEqual(meta(80));
    await store.savePage([record('3', 120)], meta(120), 100);
    expect((await store.loadReplica()).meta).toEqual(meta(80));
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

  test('mergePending merges into the waiting write of each record', async () => {
    const store = await make();
    await store.putPending(pending('a', 1, 1000));
    const stored = await store.mergePending(
      [
        { id: 'b', kind: 'set', patch: { reps: 5 } },
        { id: 'a', kind: 'set', patch: { weight_g: 2000 }, hidden: true },
        { id: 'b', kind: 'set', patch: { set_no: 2 } },
      ],
      4000,
    );
    // Patch over patch, a new rev from the store's count, above every rev it holds; a merged write keeps its place and
    // its queue time.
    const a = { id: 'a', kind: 'set', patch: { reps: 1, weight_g: 2000 }, hidden: true, rev: 3, queuedAtMs: 1000 };
    const b = { id: 'b', kind: 'set', patch: { reps: 5, set_no: 2 }, rev: 4, queuedAtMs: 4000 };
    expect(stored).toEqual([{ ...b, patch: { reps: 5 }, rev: 2 }, a, b]);
    expect(await store.outbox()).toEqual([a, b]);
    // A write that says nothing of hidden keeps the waiting one's.
    await store.mergePending([{ id: 'a', kind: 'set', patch: { reps: 3 } }], 5000);
    expect((await store.outbox())[0]).toEqual({ ...a, patch: { reps: 3, weight_g: 2000 }, rev: 5 });
  });

  test('a rev is never reused after its entry left', async () => {
    const store = await make();
    const write = { id: 'x', kind: 'set' as const, patch: { reps: 1 } };
    const [first] = await store.mergePending([write], 1000);
    expect(await store.removePending('x', first!.rev)).toBe(true);
    const [second] = await store.mergePending([write], 2000);
    expect(second!.rev > first!.rev).toBe(true);
    // A late reply to the first does not take the second.
    expect(await store.removePending('x', first!.rev)).toBe(false);
    expect(await store.outbox()).toEqual([second]);
  });

  test('a rev is never reused after its entry was refused', async () => {
    const store = await make();
    const write = { id: 'x', kind: 'set' as const, patch: { reps: 1 } };
    const [first] = await store.mergePending([write], 1000);
    await store.refuse(refusal(first!));
    const [second] = await store.mergePending([write], 2000);
    expect(second!.rev > first!.rev).toBe(true);
    // A late refusal of the first leaves the second waiting.
    await store.refuse(refusal(first!));
    expect(await store.outbox()).toEqual([second]);
  });

  test('clearReplica keeps the count of revs', async () => {
    const store = await make();
    const write = { id: 'x', kind: 'set' as const, patch: { reps: 1 } };
    const [first] = await store.mergePending([write], 1000);
    await store.removePending('x', first!.rev);
    await store.savePage([record('1', 1)], meta(1), 0);
    await store.clearReplica();
    const [second] = await store.mergePending([write], 2000);
    expect(second!.rev > first!.rev).toBe(true);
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

  test('removePending keeps the newest confirmed change number of its database, in the same write', async () => {
    const store = await make();
    expect(await store.confirmed()).toBe(null);
    await store.putPending(pending('s1', 1));
    await store.putPending(pending('s2', 1));
    await store.putPending(pending('s3', 1));
    expect(await store.removePending('s1', 1, { dbId: 'a', changeNo: 12 })).toBe(true);
    expect(await store.confirmed()).toEqual({ dbId: 'a', changeNo: 12 });
    // An older reply landing late does not take it back.
    await store.removePending('s2', 1, { dbId: 'a', changeNo: 9 });
    expect(await store.confirmed()).toEqual({ dbId: 'a', changeNo: 12 });
    // Another database starts over.
    await store.removePending('s3', 1, { dbId: 'b', changeNo: 3 });
    expect(await store.confirmed()).toEqual({ dbId: 'b', changeNo: 3 });
    // A rev that is not waiting still counts as confirmed: the server stored it.
    await store.removePending('s9', 4, { dbId: 'b', changeNo: 5 });
    expect(await store.confirmed()).toEqual({ dbId: 'b', changeNo: 5 });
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
    await store.savePage([record('1', 1)], meta(1), 0);
    await store.putPending(pending('a'));
    await store.putPending(pending('b'));
    await store.refuse(refusal(pending('b')));
    await store.clearReplica();
    expect(await store.loadReplica()).toEqual({ records: [], meta: null });
    expect(await store.outbox()).toEqual([pending('a')]);
    expect(await store.refused()).toEqual([refusal(pending('b'))]);
  });
}
