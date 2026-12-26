import { memoryStore, openLocalStore } from './localStore';
import { runLocalStoreSuite } from './localStoreSuite';

runLocalStoreSuite(async () => memoryStore(), { test, expect });

test('without IndexedDB the store is in memory', async () => {
  expect((await openLocalStore()).durable).toBe(false);
});

test('an IndexedDB that does not open leaves the store in memory', async () => {
  vi.stubGlobal('indexedDB', {
    open: () => {
      throw new Error('private mode');
    },
  });
  expect((await openLocalStore()).durable).toBe(false);
  vi.unstubAllGlobals();
});
