import { seedRecords, snapshotOf } from '../../test/snapshot';
import { ApiError, type ApiClient } from '../api/client';
import type { ChangesPage, PulledRecord, WebWrite, WriteReply } from '../api/types';
import { memoryStore, openLocalStore, type LocalStore } from './localStore';
import { SEED_SETTINGS_ID } from './records';
import { Replica, StaleError } from './replica';
import { resetServerClockForTest, restoreServerOffset, serverOffset } from './serverClock';
import { loggedOut } from './sessionMarks';

const DB_A = 'a'.repeat(32);
const DB_B = 'b'.repeat(32);

function plate(id: string, changeNo: number, count = 1, hidden = false): PulledRecord {
  return {
    id,
    kind: 'weight_chip',
    changed_at_ms: changeNo,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden,
    data: { weight_g: 1000, count },
    change_no: changeNo,
  };
}

function page(records: PulledRecord[], more = false, dbId = DB_A, next = records.at(-1)?.change_no ?? 0): ChangesPage {
  return { records, next, more, db_id: dbId };
}

/** An `ApiClient` whose `changes` and `writeRecords` answer the scripted replies in order. */
function fakeApi(pages: (ChangesPage | Error)[], writes: (WriteReply | Error)[] = []) {
  const take = <T>(queue: (T | Error)[]): Promise<T> => {
    const reply = queue.shift();
    if (reply === undefined) return Promise.reject(new Error('no scripted reply'));
    return reply instanceof Error ? Promise.reject(reply) : Promise.resolve(reply);
  };
  const changes = vi.fn((since: number, limit?: number) => {
    void since;
    void limit;
    return take(pages);
  });
  const writeRecords = vi.fn((records: WebWrite[]) => {
    void records;
    return take(writes);
  });
  return { api: { changes, writeRecords } as unknown as ApiClient, changes, writeRecords };
}

const ids = (replica: Replica) => replica.snapshot().plates.map((c) => c.id);
const write: WebWrite = { id: 'x', kind: 'weight_chip', hidden: false, data: {}, base_change_no: 1 };

test('loads page by page until more is false', async () => {
  const { api, changes } = fakeApi([page([plate('1', 1)], true), page([plate('2', 2)], true), page([plate('3', 3)])]);
  const replica = new Replica(api);
  await replica.load();
  expect(changes.mock.calls).toEqual([
    [0, 500],
    [1, 500],
    [2, 500],
  ]);
  expect(ids(replica)).toEqual(['1', '2', '3']);
});

test('a whole pull that fails part way goes on from its last page, not from 0 (R1)', async () => {
  const gone = new ApiError(0, 'offline', 'slow link');
  const { api, changes } = fakeApi([
    page([plate('1', 1)], true),
    page([plate('2', 2)], true),
    gone,
    page([plate('3', 3)]),
  ]);
  const replica = new Replica(api);
  await expect(replica.load()).rejects.toBe(gone);
  await replica.refresh();
  expect(changes.mock.calls).toEqual([
    [0, 500],
    [1, 500],
    [2, 500],
    [2, 500],
  ]);
  expect(ids(replica)).toEqual(['1', '2', '3']);
});

test('a resumed pull whose next page is of another database starts over', async () => {
  const { api, changes } = fakeApi([
    page([plate('1', 1)], true),
    new ApiError(0, 'offline', 'slow link'),
    page([plate('9', 9)], false, DB_B),
    page([plate('7', 7)], false, DB_B),
  ]);
  const replica = new Replica(api);
  await replica.load().catch(() => {});
  await replica.refresh();
  expect(changes.mock.calls.map(([since]) => since)).toEqual([0, 1, 1, 0]);
  expect(ids(replica)).toEqual(['7']);
});

test('refresh goes on from the cursor and keeps the newer version', async () => {
  const { api, changes } = fakeApi(
    [page([plate('1', 5, 3)]), page([plate('1', 4, 9), plate('2', 6)]), page([], false, DB_A, 6)],
  );
  const replica = new Replica(api);
  const listener = vi.fn();
  replica.subscribe(listener);
  await replica.load();
  const first = replica.snapshot();
  await replica.refresh();
  expect(changes).toHaveBeenLastCalledWith(5, 500);
  expect(replica.snapshot().plates.map((c) => c.count)).toEqual([3, 1]);
  expect(replica.snapshot()).not.toBe(first);
  expect(listener).toHaveBeenCalledTimes(2);

  const second = replica.snapshot();
  await replica.refresh();
  expect(replica.snapshot()).toBe(second);
  expect(listener).toHaveBeenCalledTimes(2);
});

test('new_db_id_resets_the_replica', async () => {
  const { api, changes } = fakeApi([
    page([plate('1', 1), plate('2', 2), plate('3', 3)]),
    page([], false, DB_B, 3),
    page([plate('4', 1)], false, DB_B),
    page([], false, DB_B, 1),
  ]);
  const replica = new Replica(api);
  await replica.load();
  await replica.refresh();
  expect(changes.mock.calls.slice(1)).toEqual([
    [3, 500],
    [0, 500],
  ]);
  expect(ids(replica)).toEqual(['4']);
  await replica.refresh();
  expect(changes).toHaveBeenLastCalledWith(1, 500);
});

test('a database that changes between pages starts over', async () => {
  const { api } = fakeApi(
    [page([plate('1', 1)], true), page([plate('9', 2)], false, DB_B), page([plate('4', 1)], false, DB_B)],
  );
  const replica = new Replica(api);
  await replica.load();
  expect(ids(replica)).toEqual(['4']);
});

test('a failed reload keeps what was there and tries again', async () => {
  const { api } = fakeApi([
    page([plate('1', 1)]),
    page([], false, DB_B, 1),
    new ApiError(0, 'offline', ''),
    page([], false, DB_B, 1),
    page([plate('4', 1)], false, DB_B),
  ]);
  const replica = new Replica(api);
  await replica.load();
  await expect(replica.refresh()).rejects.toThrow('offline');
  expect(ids(replica)).toEqual(['1']);
  await replica.refresh();
  expect(ids(replica)).toEqual(['4']);
});

test('save applies the stored versions', async () => {
  const stored = plate('1', 7, 5);
  const { api, changes, writeRecords } = fakeApi(
    [page([plate('1', 1)]), page([])],
    [{ records: [stored], db_id: DB_A }],
  );
  const replica = new Replica(api);
  await replica.load();
  await expect(replica.save([write])).resolves.toEqual([stored]);
  expect(writeRecords).toHaveBeenCalledWith([write]);
  expect(replica.snapshot().plates[0]?.count).toBe(5);
  // The cursor stays: a change between it and the write is still to be pulled.
  await replica.refresh();
  expect(changes).toHaveBeenLastCalledWith(1, 500);
});

test('a save answered by another database reloads', async () => {
  const stored = plate('5', 2);
  const { api, changes } = fakeApi(
    [page([plate('1', 1)]), page([plate('4', 1), stored], false, DB_B)],
    [{ records: [stored], db_id: DB_B }],
  );
  const replica = new Replica(api);
  await replica.load();
  await replica.save([write]);
  expect(changes).toHaveBeenLastCalledWith(0, 500);
  expect(ids(replica)).toEqual(['4', '5']);
});

test('a save whose reload fails still succeeds', async () => {
  const stored = plate('5', 2);
  const { api } = fakeApi(
    [page([plate('1', 1)]), new ApiError(0, 'offline', '')],
    [{ records: [stored], db_id: DB_B }],
  );
  const replica = new Replica(api);
  await replica.load();
  await expect(replica.save([write])).resolves.toEqual([stored]);
});

test('a stale save refreshes and throws StaleError with its index', async () => {
  const { api, changes } = fakeApi(
    [page([plate('1', 1)]), page([plate('1', 2, 8)])],
    [new ApiError(409, 'stale', '', 1)],
  );
  const replica = new Replica(api);
  await replica.load();
  const error: unknown = await replica.save([write, write]).catch((e: unknown) => e);
  expect(error).toBeInstanceOf(StaleError);
  expect((error as StaleError).index).toBe(1);
  expect(changes).toHaveBeenLastCalledWith(1, 500);
  expect(replica.snapshot().plates[0]?.count).toBe(8);
});

test('another refusal is passed on', async () => {
  const refused = new ApiError(422, 'invalid_record', 'bad_data', 0);
  const { api } = fakeApi([], [refused]);
  await expect(new Replica(api).save([write])).rejects.toBe(refused);
});

test('hidden records stay in the snapshot with hidden true', async () => {
  const { api } = fakeApi([page([plate('1', 1, 1, true)])]);
  const replica = new Replica(api);
  await replica.load();
  expect(replica.snapshot().plates).toMatchObject([{ id: '1', hidden: true }]);
});

test('exercises and routines are sorted by name', () => {
  const { exercises, routines } = snapshotOf();
  expect(exercises.map((e) => e.name)).toEqual(exercises.map((e) => e.name).sort((a, b) => a.localeCompare(b, 'en')));
  expect(routines.map((r) => r.name)).toEqual(['Routine A', 'Routine B']);
});

test('without settings the defaults sit on the seed record id', () => {
  expect(new Replica(fakeApi([]).api).snapshot()).toMatchObject({
    rotation: null,
    settings: { id: SEED_SETTINGS_ID, changeNo: 0, hidden: false, weeklyTarget: 2, raw: {} },
  });
});

test('the newest visible settings record counts, as on the server', async () => {
  const settings = (id: string, at: number, target: number, hidden = false): PulledRecord => ({
    ...plate(id, at),
    kind: 'settings',
    hidden,
    data: { weekly_target: target },
  });
  const seeded = seedRecords.find((r) => r.id === SEED_SETTINGS_ID)!;
  const { api } = fakeApi([page([seeded, settings('1', 30, 4), settings('2', 40, 5, true)])]);
  const replica = new Replica(api);
  await replica.load();
  expect(replica.snapshot().settings).toMatchObject({ id: '1', weeklyTarget: 4 });
});

test('hidden settings leave the defaults, and a save shows the record again', async () => {
  const seeded = seedRecords.find((r) => r.id === SEED_SETTINGS_ID)!;
  const { api } = fakeApi([page([{ ...seeded, hidden: true, change_no: 30, data: { weekly_target: 5 } }])]);
  const replica = new Replica(api);
  await replica.load();
  expect(replica.snapshot().settings).toMatchObject({ weeklyTarget: 2, hidden: false, changeNo: 30 });
});

test('knows whether the server answered the last exchange, and tells each one', async () => {
  const offline = new ApiError(0, 'offline', 'no');
  const { api } = fakeApi([offline, page([]), page([]), new ApiError(500, 'internal', 'no')], [offline]);
  const replica = new Replica(api);
  let exchanges = 0;
  const stop = replica.subscribeExchanges(() => (exchanges += 1));
  await expect(replica.load()).rejects.toBe(offline);
  expect(replica.offline()).toBe(true);
  await replica.refresh();
  expect(replica.offline()).toBe(false);
  await expect(replica.save([write])).rejects.toBe(offline);
  expect(replica.offline()).toBe(true);
  await replica.refresh();
  // A server that fails is as good as one that is gone.
  await expect(replica.refresh()).rejects.toThrow();
  expect(replica.offline()).toBe(true);
  expect(exchanges).toBe(5);
  stop();
});

test('a refusal is an answer', async () => {
  const { api } = fakeApi([page([]), new ApiError(400, 'bad_request', 'no')]);
  const replica = new Replica(api);
  await replica.load();
  await expect(replica.refresh()).rejects.toThrow();
  expect(replica.offline()).toBe(false);
});

test.each([
  ['no answer', new ApiError(0, 'offline', 'no')],
  ['a 500', new ApiError(500, 'internal', 'no')],
  ['busy', new ApiError(503, 'busy', 'no')],
])('not loaded until a pull succeeds; %s is a load error until then', async (_, error) => {
  const { api } = fakeApi([error, page([]), error]);
  const replica = new Replica(api);
  expect([replica.loaded(), replica.loadError()]).toEqual([false, false]);
  await expect(replica.load()).rejects.toBe(error);
  expect([replica.loaded(), replica.loadError()]).toEqual([false, true]);
  await replica.refresh();
  expect([replica.loaded(), replica.loadError()]).toEqual([true, false]);
  // A later failure keeps what was loaded.
  await expect(replica.refresh()).rejects.toBe(error);
  expect([replica.loaded(), replica.loadError()]).toEqual([true, false]);
  replica.clear();
  expect([replica.loaded(), replica.loadError()]).toEqual([false, false]);
});

test('a load that fails after clear says nothing about the next session', async () => {
  let fail: (error: Error) => void = () => {};
  const changes = vi.fn(() => new Promise<ChangesPage>((_, reject) => (fail = reject)));
  const replica = new Replica({ changes } as unknown as ApiClient);
  const loading = replica.load();
  await vi.waitFor(() => expect(changes).toHaveBeenCalled());
  void replica.clear();
  fail(new ApiError(500, 'internal', 'no'));
  await expect(loading).rejects.toThrow();
  expect([replica.loadError(), replica.offline()]).toEqual([false, false]);
});

test('clear drops the records, tells the subscribers, and the next load starts over', async () => {
  const { api, changes } = fakeApi([page([plate('1', 1)]), page([plate('2', 2)])]);
  const replica = new Replica(api);
  await replica.load();
  const listener = vi.fn();
  replica.subscribe(listener);
  replica.clear();
  expect(ids(replica)).toEqual([]);
  expect(listener).toHaveBeenCalledTimes(1);
  // No cursor and no database held: the next load pulls everything.
  await replica.load();
  expect(changes.mock.calls.at(-1)).toEqual([0, 500]);
  expect(ids(replica)).toEqual(['2']);
});

test('what was under way or waiting at a clear brings nothing back', async () => {
  let answer: (reply: ChangesPage) => void = () => {};
  const changes = vi.fn(() => new Promise<ChangesPage>((resolve) => (answer = resolve)));
  const writeRecords = vi.fn(() => Promise.resolve({ records: [plate('9', 9)], db_id: DB_A }));
  const replica = new Replica({ changes, writeRecords } as unknown as ApiClient);
  const loading = replica.load();
  const waiting = replica.refresh();
  const saving = replica.save([write]);
  await vi.waitFor(() => expect(changes).toHaveBeenCalled());
  replica.clear();
  answer(page([plate('1', 1)], true));
  await Promise.all([loading, waiting, saving]);
  expect(ids(replica)).toEqual([]);
  expect(changes).toHaveBeenCalledTimes(1);
  // The write was asked for: it is still sent.
  expect(writeRecords).toHaveBeenCalledTimes(1);
});

test('a listener that throws does not fail the exchange', async () => {
  const thrown: (() => void)[] = [];
  const queued = vi.spyOn(globalThis, 'queueMicrotask').mockImplementation((task) => void thrown.push(task));
  const replica = new Replica(fakeApi([page([])]).api);
  replica.subscribeExchanges(() => {
    throw new Error('listener');
  });
  await expect(replica.load()).resolves.toBeUndefined();
  queued.mockRestore();
  expect(thrown[0]).toThrow('listener');
});

const EXPIRES = Date.now() + 86_400_000;

const meta = (cursor: number, dbId = DB_A) => ({
  cursor,
  dbId,
  serverOffsetMs: null,
  username: 'alex',
  sessionExpiresAtMs: EXPIRES,
});

async function cached(records: PulledRecord[], cursor: number): Promise<LocalStore> {
  const store = memoryStore();
  await store.savePage(records, meta(cursor), 0);
  return store;
}

const cachedIds = async (store: LocalStore) => (await store.loadReplica()).records.map((r) => r.id).sort();

afterEach(() => resetServerClockForTest());

test('starts from the cache, then pulls from its cursor', async () => {
  const store = await cached([plate('1', 1)], 1);
  await store.savePage([], { ...meta(1), serverOffsetMs: 4000 }, 1);
  const { api, changes } = fakeApi([new ApiError(0, 'offline', ''), page([plate('2', 2)])]);
  const replica = new Replica(api, { store });
  await expect(replica.restore()).resolves.toBe('alex');
  expect([replica.loaded(), ids(replica)]).toEqual([true, ['1']]);
  expect(serverOffset()).toBe(4000);
  expect(changes).not.toHaveBeenCalled();
  await expect(replica.load('alex', EXPIRES)).rejects.toThrow('offline');
  expect([replica.loadError(), ids(replica)]).toEqual([false, ['1']]);
  await replica.refresh();
  expect(changes.mock.calls).toEqual([
    [1, 500],
    [1, 500],
  ]);
  expect(ids(replica)).toEqual(['1', '2']);
});

test('load alone reads the cache first', async () => {
  const { api, changes } = fakeApi([page([plate('2', 2)])]);
  const replica = new Replica(api, { store: await cached([plate('1', 1)], 1) });
  await replica.load('alex', EXPIRES);
  expect(changes.mock.calls).toEqual([[1, 500]]);
  expect(ids(replica)).toEqual(['1', '2']);
});

test('without a cache restore gives no user', async () => {
  const replica = new Replica(fakeApi([]).api);
  await expect(replica.restore()).resolves.toBeNull();
  expect(replica.loaded()).toBe(false);
});

test('a pulled page is cached with its cursor', async () => {
  restoreServerOffset(250);
  const store = memoryStore();
  const save = vi.spyOn(store, 'savePage');
  const { api } = fakeApi([page([plate('1', 1)], true), page([plate('2', 2)]), page([plate('3', 3)])]);
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  await replica.refresh();
  expect(save.mock.calls.map(([records, saved]) => [records.map((r) => r.id), saved.cursor])).toEqual([
    [['1'], 1],
    [['2'], 2],
    [['3'], 3],
  ]);
  expect((await store.loadReplica()).meta).toEqual({ ...meta(3), serverOffsetMs: 250 });
  expect(save.mock.calls.map((call) => call[2])).toEqual([0, 1, 2]);
});

test('the stored versions of a save are cached, the cursor unmoved', async () => {
  const store = memoryStore();
  const { api } = fakeApi([page([plate('1', 1)])], [{ records: [plate('5', 7)], db_id: DB_A }]);
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  await replica.save([write]);
  expect(await cachedIds(store)).toEqual(['1', '5']);
  expect((await store.loadReplica()).meta?.cursor).toBe(1);
});

test('a new db_id empties the cache', async () => {
  const store = await cached([plate('1', 1), plate('2', 2)], 2);
  const save = vi.spyOn(store, 'savePage');
  // The first answer is part of the new database, from the old cursor: it is not cached.
  const { api, changes } = fakeApi([page([plate('9', 3)], false, DB_B), page([plate('4', 1)], false, DB_B)]);
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  expect(changes.mock.calls).toEqual([
    [2, 500],
    [0, 500],
  ]);
  expect(save).toHaveBeenCalledTimes(1);
  expect(await cachedIds(store)).toEqual(['4']);
  expect((await store.loadReplica()).meta).toEqual(meta(1, DB_B));
});

test('a cache that cannot be written is left as it was', async () => {
  const store = await cached([plate('1', 1)], 1);
  const save = vi.spyOn(store, 'savePage').mockRejectedValueOnce(new Error('quota'));
  const { api } = fakeApi([page([plate('2', 2)], true), page([plate('3', 3)])]);
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  expect(ids(replica)).toEqual(['1', '2', '3']);
  // A later cursor over the missing page would hide it for good.
  expect(save).toHaveBeenCalledTimes(1);
  expect(await cachedIds(store)).toEqual(['1']);
  expect((await store.loadReplica()).meta?.cursor).toBe(1);
});

test('a cache that cannot be read is pulled over', async () => {
  const store = memoryStore();
  vi.spyOn(store, 'loadReplica').mockRejectedValue(new Error('broken'));
  const replica = new Replica(fakeApi([page([plate('1', 1)])]).api, { store });
  await replica.load('alex', EXPIRES);
  expect(ids(replica)).toEqual(['1']);
});

test('after a clear, until the next load, nothing is pulled or written to the cache', async () => {
  const store = memoryStore();
  const reply = { records: [plate('5', 7)], db_id: DB_A };
  const { api, changes } = fakeApi([page([plate('1', 1)]), page([plate('2', 2)])], [reply]);
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  await replica.clear();
  const savePage = vi.spyOn(store, 'savePage');
  await replica.refresh();
  await replica.save([write]);
  await replica.accept(reply);
  expect(changes).toHaveBeenCalledTimes(1);
  expect(savePage).not.toHaveBeenCalled();
  expect(ids(replica)).toEqual([]);
  await replica.load('alex', EXPIRES);
  expect(await cachedIds(store)).toEqual(['2']);
});

test('clear erases the cache, not the outbox', async () => {
  const store = await cached([plate('1', 1)], 1);
  const waiting = { id: 'x', kind: 'set' as const, patch: {}, rev: 1, queuedAtMs: 1 };
  await store.putPending(waiting);
  const replica = new Replica(fakeApi([]).api, { store });
  await replica.restore();
  await expect(replica.clear()).resolves.toBe(true);
  expect(await store.loadReplica()).toEqual({ records: [], meta: null });
  expect(await store.outbox()).toEqual([waiting]);
  expect([replica.loaded(), ids(replica)]).toEqual([false, []]);
});

test('a clear while the cache is read brings nothing back', async () => {
  const replica = new Replica(fakeApi([]).api, { store: await cached([plate('1', 1)], 1) });
  const restoring = replica.restore();
  await Promise.resolve();
  void replica.clear();
  await expect(restoring).resolves.toBeNull();
  expect(ids(replica)).toEqual([]);
});

test('a save after another tab erased the cache writes nothing into it', async () => {
  const store = memoryStore();
  const { api } = fakeApi(
    [page([plate('1', 1)]), page([plate('2', 2)])],
    [{ records: [plate('5', 7)], db_id: DB_A }],
  );
  const replica = new Replica(api, { store });
  await replica.load('alex', EXPIRES);
  await store.clearReplica();
  await replica.save([write]);
  await replica.refresh();
  expect(await store.loadReplica()).toEqual({ records: [], meta: null });
});

test('a cache that cannot be erased is not read, and goes at a later login', async () => {
  const store = await cached([plate('1', 1)], 1);
  const waiting = { id: 'x', kind: 'set' as const, patch: {}, rev: 1, queuedAtMs: 1 };
  await store.putPending(waiting);
  const broken = vi.spyOn(store, 'clearReplica').mockRejectedValue(new Error('broken'));
  await expect(new Replica(fakeApi([]).api, { store }).clear()).resolves.toBe(false);
  expect(broken).toHaveBeenCalledTimes(2);

  // The next start.
  const next = new Replica(fakeApi([page([plate('2', 2)])]).api, { store });
  await expect(next.restore()).resolves.toBeNull();
  expect(next.loaded()).toBe(false);
  await next.load('alex', EXPIRES);
  expect(ids(next)).toEqual(['2']);
  expect(loggedOut.isSet()).toBe(true);
  expect(await cachedIds(store)).toEqual(['1']);

  broken.mockRestore();
  const later = new Replica(fakeApi([page([plate('3', 3)])]).api, { store });
  await later.load('alex', EXPIRES);
  expect(loggedOut.isSet()).toBe(false);
  expect(await cachedIds(store)).toEqual(['3']);
  expect(await store.outbox()).toEqual([waiting]);
});

test.each([
  ['whose session is still on', 60_000, 0, 'alex'],
  ['whose session has ended', -60_000, 0, null],
  // By the server's clock, two minutes ahead of this one.
  ['whose session has ended by the server', 60_000, 120_000, null],
  ['with no end of session', null, 0, null],
])('without the server a cache %s gives the user %#', async (_, left, offset, user) => {
  const store = memoryStore();
  const sessionExpiresAtMs = left === null ? null : Date.now() + left;
  await store.savePage([plate('1', 1)], { ...meta(1), serverOffsetMs: offset, sessionExpiresAtMs }, 0);
  const replica = new Replica(fakeApi([]).api, { store });
  await expect(replica.restore({ offline: true })).resolves.toBe(user);
  expect(await cachedIds(store)).toEqual(user === null ? [] : ['1']);
});

test('refreshes do not move the end of the session', async () => {
  const store = await cached([plate('1', 1)], 1);
  const replica = new Replica(fakeApi([page([plate('2', 2)]), page([plate('3', 3)])]).api, { store });
  await replica.load('alex', EXPIRES);
  await replica.refresh();
  expect((await store.loadReplica()).meta?.sessionExpiresAtMs).toBe(EXPIRES);
});

test('a login that says no end of session leaves none in the cache', async () => {
  const store = await cached([plate('1', 1)], 1);
  const replica = new Replica(fakeApi([page([])]).api, { store });
  await replica.load('alex');
  expect((await store.loadReplica()).meta?.sessionExpiresAtMs).toBeNull();
});

test('with a database that did not open, a log-out stays marked', async () => {
  vi.stubGlobal('indexedDB', {
    open: () => {
      throw new Error('blocked');
    },
  });
  const store = await openLocalStore();
  vi.unstubAllGlobals();
  const replica = new Replica(fakeApi([page([plate('1', 1)])]).api, { store });
  await expect(replica.clear()).resolves.toBe(false);
  await replica.load('alex', EXPIRES);
  expect(loggedOut.isSet()).toBe(true);
  expect(ids(replica)).toEqual(['1']);
});

test('without IndexedDB a login takes the log-out mark away', async () => {
  const replica = new Replica(fakeApi([page([])]).api, { store: await openLocalStore() });
  await expect(replica.clear()).resolves.toBe(true);
  await replica.load('alex', EXPIRES);
  expect(loggedOut.isSet()).toBe(false);
});

test('pending writes lie over the held records in the snapshot', async () => {
  const held: PulledRecord = {
    id: 'session',
    kind: 'session',
    changed_at_ms: 800,
    approx: false,
    writer: 'd1'.repeat(16),
    hidden: false,
    data: { routine_id: null, variant: 1, started_at_ms: 800, day: '2026-12-26' },
    change_no: 3,
  };
  const replica = new Replica(fakeApi([page([held])]).api);
  await replica.load();
  const listener = vi.fn();
  replica.subscribe(listener);
  const set = { session_id: 'session', exercise_id: 'e', set_no: 1, weight_g: 60000, reps: 8, logged_at_ms: 900 };
  replica.showPending([
    { id: 'session', kind: 'session', patch: { variant: 2 }, rev: 1, queuedAtMs: 950 },
    { id: 'set', kind: 'set', patch: set, rev: 1, queuedAtMs: 950 },
  ]);
  expect(listener).toHaveBeenCalledTimes(1);
  const sessions = () => replica.snapshot().sessions.map((s) => [s.variant, s.day, s.hidden, s.changeNo]);
  // The held one keeps its other keys and its change_no; a new one has none yet.
  expect(sessions()).toEqual([[2, '2026-12-26', false, 3]]);
  expect(replica.snapshot().sets.map((s) => [s.id, s.weightG, s.reps, s.changeNo])).toEqual([['set', 60000, 8, 0]]);
  expect(replica.heldRecord('session')).toEqual(held);
  expect(replica.heldRecord('set')).toBeUndefined();
  // A hide alone leaves the held data.
  replica.showPending([{ id: 'session', kind: 'session', patch: {}, hidden: true, rev: 2, queuedAtMs: 950 }]);
  expect(sessions()).toEqual([[1, '2026-12-26', true, 3]]);
  expect(replica.snapshot().sets).toEqual([]);
  replica.showPending([]);
  expect(sessions()).toEqual([[1, '2026-12-26', false, 3]]);
});

test('accept takes the stored versions of a write the outbox sent, into the cache too', async () => {
  const store = await cached([plate('1', 3)], 3);
  const replica = new Replica(fakeApi([page([])]).api, { store });
  await replica.load('alex', EXPIRES);
  const exchanged = vi.fn();
  replica.subscribeExchanges(exchanged);
  await replica.accept({ records: [plate('1', 4, 9)], db_id: DB_A });
  expect(replica.snapshot().plates.map((p) => p.count)).toEqual([9]);
  expect((await store.loadReplica()).records).toEqual([plate('1', 4, 9)]);
  await Promise.resolve();
  expect(exchanged).toHaveBeenCalledTimes(1);
});

test('a reply accepted after a clear brings nothing back', async () => {
  const replica = new Replica(fakeApi([page([plate('1', 3)])]).api);
  await replica.load();
  const accepted = replica.accept({ records: [plate('2', 4)], db_id: DB_A });
  void replica.clear();
  await accepted;
  expect(ids(replica)).toEqual([]);
});
