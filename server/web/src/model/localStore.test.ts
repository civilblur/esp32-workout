import { memoryStore, OPEN_TIMEOUT_MS, openLocalStore } from './localStore';
import { runLocalStoreSuite } from './localStoreSuite';

runLocalStoreSuite(async () => memoryStore(), { test, expect });

test('without IndexedDB the store is in memory, and erasing it erases all there is', async () => {
  const store = await openLocalStore();
  expect(store.durable).toBe(false);
  await expect(store.clearReplica()).resolves.toBeUndefined();
});

test('an IndexedDB that does not open leaves the store in memory, which cannot erase it', async () => {
  vi.stubGlobal('indexedDB', {
    open: () => {
      throw new Error('private mode');
    },
  });
  const store = await openLocalStore();
  expect(store.durable).toBe(false);
  await expect(store.clearReplica()).rejects.toThrow('not erased');
  vi.unstubAllGlobals();
});

type Request = { onblocked?: () => void; onsuccess?: () => void; result?: { close(): void } };

function stubOpen(): Request {
  const request: Request = {};
  vi.stubGlobal('indexedDB', { open: () => request });
  return request;
}

test('an open that never answers leaves the store in memory, and a late one is closed', async () => {
  vi.useFakeTimers();
  const request = stubOpen();
  let durable: boolean | undefined;
  void openLocalStore().then((store) => (durable = store.durable));
  await vi.advanceTimersByTimeAsync(OPEN_TIMEOUT_MS - 1);
  expect(durable).toBeUndefined();
  await vi.advanceTimersByTimeAsync(1);
  expect(durable).toBe(false);
  const close = vi.fn();
  request.result = { close };
  request.onsuccess?.();
  expect(close).toHaveBeenCalled();
  vi.useRealTimers();
  vi.unstubAllGlobals();
});

test('a blocked open leaves the store in memory', async () => {
  const request = stubOpen();
  const opening = openLocalStore();
  request.onblocked?.();
  const store = await opening;
  expect(store.durable).toBe(false);
  // What it holds is dropped all the same.
  await store.savePage([], { cursor: 1, dbId: 'a', serverOffsetMs: null, username: 'u', sessionExpiresAtMs: null }, 0);
  await expect(store.clearReplica()).rejects.toThrow('not erased');
  expect((await store.loadReplica()).meta).toBeNull();
  vi.unstubAllGlobals();
});
