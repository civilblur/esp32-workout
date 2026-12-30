import { act, renderHook } from '@testing-library/react';
import type { ReactNode } from 'react';

import { fakeApi } from '../../test/fakeApi';
import { ApiError } from '../api/client';
import { Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
import { isOfflineError, useSaveWhenBack } from './useSaveWhenBack';

const page = { records: [], next: 1, more: false, db_id: 'd' };

async function setup() {
  let down = false;
  const api = fakeApi({
    changes: () => (down ? Promise.reject(new ApiError(0, 'offline', 'no')) : Promise.resolve(page)),
  });
  const replica = new Replica(api);
  await replica.load();
  const wrapper = ({ children }: { children: ReactNode }) => <ReplicaProvider replica={replica}>{children}</ReplicaProvider>;
  return { replica, wrapper, setDown: (d: boolean) => (down = d) };
}

test('only no answer counts as offline: a refusal or a server error does not', () => {
  expect(isOfflineError(new ApiError(0, 'offline', ''))).toBe(true);
  expect(isOfflineError(new ApiError(500, 'internal', ''))).toBe(false);
  expect(isOfflineError(new ApiError(409, 'stale', ''))).toBe(false);
  expect(isOfflineError(new Error('x'))).toBe(false);
});

test('while waiting, the save runs once the server answers again, the latest one, and not while it is gone (F08)', async () => {
  const { replica, wrapper, setDown } = await setup();
  const first = vi.fn();
  const latest = vi.fn();
  const hook = renderHook(({ waiting, save }) => useSaveWhenBack(waiting, save), {
    wrapper,
    initialProps: { waiting: true, save: first },
  });
  setDown(true);
  await act(() => replica.refresh().catch(() => {}));
  expect(first).not.toHaveBeenCalled();
  hook.rerender({ waiting: true, save: latest });
  setDown(false);
  await act(() => replica.refresh());
  expect(first).not.toHaveBeenCalled();
  expect(latest).toHaveBeenCalled();
  // Not waiting: nothing.
  latest.mockClear();
  hook.rerender({ waiting: false, save: latest });
  await act(() => replica.refresh());
  await act(async () => void window.dispatchEvent(new Event('online')));
  expect(latest).not.toHaveBeenCalled();
});
