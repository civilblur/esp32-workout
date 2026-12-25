import { act, render, renderHook, screen } from '@testing-library/react';
import type { ReactNode } from 'react';

import type { ApiClient } from '../api/client';
import type { ChangesPage } from '../api/types';
import { Replica } from './replica';
import { ReplicaProvider, useReplica, useSnapshot } from './ReplicaProvider';

const handle = (name: string): ChangesPage => ({
  records: [
    {
      id: '1',
      kind: 'handle',
      changed_at_ms: 1,
      approx: false,
      writer: 'd1'.repeat(16),
      hidden: false,
      data: { name },
      change_no: 1,
    },
  ],
  next: 1,
  more: false,
  db_id: 'a'.repeat(32),
});

function setup() {
  const changes = vi.fn(() => Promise.resolve(handle('Bar')));
  const replica = new Replica({ changes } as unknown as ApiClient);
  const wrapper = ({ children }: { children: ReactNode }) => (
    <ReplicaProvider replica={replica}>{children}</ReplicaProvider>
  );
  return { changes, replica, wrapper };
}

function showPage(state: 'visible' | 'hidden') {
  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue(state);
  document.dispatchEvent(new Event('visibilitychange'));
}

afterEach(() => {
  vi.useRealTimers();
  vi.restoreAllMocks();
});

test('pages read the snapshot and see its changes', async () => {
  const { replica, wrapper } = setup();
  function Names() {
    return <p>{useSnapshot().handles.map((h) => h.name).join()}</p>;
  }
  render(<Names />, { wrapper });
  await act(() => replica.load());
  expect(screen.getByText('Bar')).toBeInTheDocument();
  expect(renderHook(() => useReplica(), { wrapper }).result.current).toBe(replica);
});

test('refreshes when the page becomes visible and every 60 s', async () => {
  vi.useFakeTimers();
  const { changes, wrapper } = setup();
  const view = renderHook(() => useSnapshot(), { wrapper });
  expect(changes).not.toHaveBeenCalled();
  await act(async () => showPage('hidden'));
  expect(changes).not.toHaveBeenCalled();
  await act(async () => showPage('visible'));
  expect(changes).toHaveBeenCalledTimes(1);
  await act(() => vi.advanceTimersByTimeAsync(60_000));
  expect(changes).toHaveBeenCalledTimes(2);

  view.unmount();
  await act(async () => showPage('visible'));
  await act(() => vi.advanceTimersByTimeAsync(60_000));
  expect(changes).toHaveBeenCalledTimes(2);
});

test('a failed refresh is left to the next one', async () => {
  const { changes, wrapper } = setup();
  changes.mockRejectedValueOnce(new Error('offline'));
  renderHook(() => useSnapshot(), { wrapper });
  await act(async () => showPage('visible'));
  await act(async () => showPage('visible'));
  expect(changes).toHaveBeenCalledTimes(2);
});

test('a page that renders again stays subscribed', () => {
  const { replica, wrapper } = setup();
  const subscribe = vi.spyOn(replica, 'subscribe');
  const view = renderHook(() => useSnapshot(), { wrapper });
  view.rerender();
  view.rerender();
  expect(subscribe).toHaveBeenCalledTimes(1);
});

test('the hooks need the provider', () => {
  vi.spyOn(console, 'error').mockImplementation(() => {});
  expect(() => renderHook(() => useReplica())).toThrow('ReplicaProvider');
});
