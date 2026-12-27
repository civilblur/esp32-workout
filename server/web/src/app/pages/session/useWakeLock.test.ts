import { act, renderHook } from '@testing-library/react';

import { useWakeLock } from './useWakeLock';

let visibility: DocumentVisibilityState = 'visible';

/** A lock as the browser hands one out: `release` marks it and tells its listeners. */
function fakeLock() {
  const listeners: (() => void)[] = [];
  const lock = {
    released: false,
    addEventListener: (_type: string, listener: () => void) => void listeners.push(listener),
    release: vi.fn(() => {
      lock.released = true;
      listeners.forEach((listener) => listener());
      return Promise.resolve();
    }),
  };
  return lock;
}

function stubWakeLock(secure = true) {
  const locks: ReturnType<typeof fakeLock>[] = [];
  const request = vi.fn(() => {
    const lock = fakeLock();
    locks.push(lock);
    return Promise.resolve(lock);
  });
  Object.defineProperty(navigator, 'wakeLock', { value: { request }, configurable: true });
  vi.stubGlobal('isSecureContext', secure);
  return { request, locks };
}

async function turn(to: DocumentVisibilityState) {
  visibility = to;
  await act(async () => void document.dispatchEvent(new Event('visibilitychange')));
}

async function hold(active = true) {
  const hook = renderHook((props: { active: boolean }) => useWakeLock(props.active), { initialProps: { active } });
  await act(async () => {});
  return hook;
}

beforeEach(() => {
  visibility = 'visible';
  vi.spyOn(document, 'visibilityState', 'get').mockImplementation(() => visibility);
});

afterEach(() => {
  delete (navigator as { wakeLock?: unknown }).wakeLock;
  vi.restoreAllMocks();
  vi.unstubAllGlobals();
});

test('held while visible', async () => {
  const { request } = stubWakeLock();
  const { result } = await hold();
  expect(request).toHaveBeenCalledExactlyOnceWith('screen');
  expect(result.current).toBe('held');
});

test('asked again when visible', async () => {
  const { request, locks } = stubWakeLock();
  const { result } = await hold();
  // The browser drops the lock of a hidden page.
  await act(async () => void locks[0]!.release());
  await turn('hidden');
  expect(request).toHaveBeenCalledTimes(1);
  expect(result.current).toBe('refused');
  await turn('visible');
  expect(request).toHaveBeenCalledTimes(2);
  expect(result.current).toBe('held');
});

test('not asked while hidden', async () => {
  visibility = 'hidden';
  const { request } = stubWakeLock();
  await hold();
  expect(request).not.toHaveBeenCalled();
});

test('released on leave', async () => {
  const { locks } = stubWakeLock();
  const { unmount } = await hold();
  unmount();
  expect(locks[0]!.release).toHaveBeenCalled();
});

test('released when no longer active', async () => {
  const { locks } = stubWakeLock();
  const { rerender } = await hold();
  await act(async () => rerender({ active: false }));
  expect(locks[0]!.release).toHaveBeenCalled();
});

test('a lock granted after the page left is released', async () => {
  const { locks } = stubWakeLock();
  const { unmount } = renderHook(() => useWakeLock(true));
  unmount();
  await act(async () => {});
  expect(locks[0]!.release).toHaveBeenCalled();
});

test('refused by the browser', async () => {
  const { request } = stubWakeLock();
  request.mockRejectedValue(new Error('NotAllowedError'));
  const { result } = await hold();
  expect(result.current).toBe('refused');
});

test('unavailable over plain HTTP', async () => {
  const { request } = stubWakeLock(false);
  const { result } = await hold();
  expect(result.current).toBe('unavailable');
  expect(request).not.toHaveBeenCalled();
});

test('unavailable without the API', async () => {
  vi.stubGlobal('isSecureContext', true);
  const { result } = await hold();
  expect(result.current).toBe('unavailable');
});
