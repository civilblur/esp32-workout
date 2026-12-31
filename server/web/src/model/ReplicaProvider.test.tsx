import { act, render, renderHook, screen, waitFor } from '@testing-library/react';
import type { ReactNode } from 'react';

import { FakeSocket } from '../../test/fakeSocket';
import { ApiError, type ApiClient } from '../api/client';
import type { ChangesPage, WebWrite } from '../api/types';
import { memoryStore } from './localStore';
import { Replica } from './replica';
import {
  OFFLINE_PROBE_MS,
  QUICK_REFRESH_MS,
  ReplicaProvider,
  useOutbox,
  useOutboxState,
  useQuickRefresh,
  useReplica,
  useShownLiveState,
  useSnapshot,
} from './ReplicaProvider';
import { useRunningSession } from '../app/useRunningSession';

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

test('refreshes every 15 s while a page asks for it and the tab is visible, then every 60 s again', async () => {
  vi.useFakeTimers();
  const { changes, wrapper } = setup();
  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
  function Quick() {
    useQuickRefresh();
    return null;
  }
  const view = render(<Quick />, { wrapper });
  await act(() => vi.advanceTimersByTimeAsync(QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(1);
  await act(() => vi.advanceTimersByTimeAsync(QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(2);

  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('hidden');
  await act(() => vi.advanceTimersByTimeAsync(4 * QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(2);

  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
  view.rerender(<p />);
  await act(() => vi.advanceTimersByTimeAsync(QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(2);
  await act(() => vi.advanceTimersByTimeAsync(60_000 - QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(3);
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

const SET = { session_id: 's', exercise_id: 'e', set_no: 1, weight_g: 60000, reps: 8, logged_at_ms: 1 };

/** A replica whose server stores every write, or does not answer while `down`. */
async function withOutbox() {
  const store = memoryStore();
  const server = { down: false };
  const writeRecords = vi.fn(async (writes: WebWrite[]) => {
    if (server.down) throw new ApiError(0, 'offline', '');
    return {
      records: writes.map((w, i) => ({ ...w, changed_at_ms: 1, approx: false, writer: 'e'.repeat(32), change_no: i + 2 })),
      db_id: 'a'.repeat(32),
    };
  });
  const changes = vi.fn(() =>
    server.down ? Promise.reject(new ApiError(0, 'offline', '')) : Promise.resolve(handle('Bar')),
  );
  const replica = new Replica({ changes, writeRecords } as unknown as ApiClient, { store });
  await replica.load();
  // Written by an earlier visit, while the server was away.
  await store.mergePending([{ id: 'w1', kind: 'set', patch: SET }], 1);
  const wrapper = ({ children }: { children: ReactNode }) => (
    <ReplicaProvider replica={replica}>{children}</ReplicaProvider>
  );
  return { store, server, writeRecords, replica, wrapper };
}

test('the outbox sends once the app opens, and its state follows it', async () => {
  const { writeRecords, wrapper, store } = await withOutbox();
  const view = renderHook(() => ({ outbox: useOutbox(), state: useOutboxState() }), { wrapper });
  await waitFor(async () => expect(await store.outbox()).toEqual([]));
  expect(writeRecords).toHaveBeenCalledTimes(1);
  await waitFor(() => expect(view.result.current.state.sending).toBe(false));
  expect(view.result.current.state).toEqual({ waiting: 0, refused: 0, durable: false, sending: false, ready: true });
  // One outbox for the replica, however often the app opens.
  const again = renderHook(() => useOutbox(), { wrapper });
  expect(again.result.current).toBe(view.result.current.outbox);
});

test('the outbox sends when the browser is online again, the page is visible and after a refresh', async () => {
  const { server, writeRecords, wrapper, store, replica } = await withOutbox();
  server.down = true;
  const view = renderHook(() => useOutboxState(), { wrapper });
  await waitFor(() => expect(view.result.current).toMatchObject({ waiting: 1, sending: false }));
  const sent = async (trigger: () => unknown) => {
    await store.mergePending([{ id: `w${writeRecords.mock.calls.length}`, kind: 'set', patch: SET }], 1);
    server.down = false;
    const before = writeRecords.mock.calls.length;
    await act(async () => {
      await trigger();
    });
    await waitFor(async () => expect(await store.outbox()).toEqual([]));
    expect(writeRecords.mock.calls.length).toBeGreaterThan(before);
    await waitFor(() => expect(view.result.current.sending).toBe(false));
    server.down = true;
  };
  await sent(() => window.dispatchEvent(new Event('online')));
  await sent(() => showPage('visible'));
  await sent(() => replica.refresh());
  // Not after a refresh that went unanswered.
  await store.mergePending([{ id: 'late', kind: 'set', patch: SET }], 1);
  const before = writeRecords.mock.calls.length;
  await act(async () => {
    await replica.refresh().catch(() => {});
    await new Promise((resolve) => setTimeout(resolve, 20));
  });
  expect(writeRecords.mock.calls.length).toBe(before);
});

test('the outbox hooks need the provider', () => {
  vi.spyOn(console, 'error').mockImplementation(() => {});
  expect(() => renderHook(() => useOutbox())).toThrow('ReplicaProvider');
});

const channel = (changeNo: number) => ({ type: 'changes', change_no: changeNo, server_time_ms: 1 });

/** The app open on a replica whose cursor is at 10. */
async function withStream(page?: () => null) {
  const at = (next: number): ChangesPage => ({ ...handle('Bar'), next });
  const changes = vi.fn(() => Promise.resolve(at(10)));
  const replica = new Replica({ changes } as unknown as ApiClient);
  await replica.load();
  changes.mockClear();
  const Page = page ?? (() => null);
  const view = render(<Page />, {
    wrapper: ({ children }) => <ReplicaProvider replica={replica}>{children}</ReplicaProvider>,
  });
  const send = (changeNo: number) => act(async () => FakeSocket.last().send(channel(changeNo)));
  return { at, changes, replica, view, send };
}

test('a changes message above the cursor pulls once; one at the cursor does not', async () => {
  const { at, changes, replica, send } = await withStream();
  expect(replica.getCursor()).toBe(10);
  await send(10);
  expect(changes).not.toHaveBeenCalled();
  changes.mockResolvedValueOnce(at(12));
  await send(12);
  expect(changes.mock.calls).toEqual([[10, 500]]);
  expect(replica.getCursor()).toBe(12);
  await send(12);
  expect(changes).toHaveBeenCalledTimes(1);
});

test('messages during a pull queue one more pull at most, and only when it left something out', async () => {
  const { at, changes, send } = await withStream();
  let answer: (page: ChangesPage) => void = () => {};
  const held = () => new Promise<ChangesPage>((resolve) => (answer = resolve));
  changes.mockImplementationOnce(held);
  await send(11);
  await send(12);
  await send(13);
  expect(changes).toHaveBeenCalledTimes(1);
  changes.mockResolvedValueOnce(at(13));
  await act(async () => answer(at(11)));
  expect(changes).toHaveBeenCalledTimes(2);

  changes.mockImplementationOnce(held);
  await send(14);
  await send(15);
  await act(async () => answer(at(15)));
  expect(changes).toHaveBeenCalledTimes(3);
});

test('a failed pull for a message is not repeated by itself, and the next message pulls again', async () => {
  const { changes, send } = await withStream();
  changes.mockRejectedValueOnce(new ApiError(0, 'offline', ''));
  await send(11);
  expect(changes).toHaveBeenCalledTimes(1);
  await send(11);
  expect(changes).toHaveBeenCalledTimes(2);
});

test('the stream closes with the app, as at a log-out', async () => {
  const { view } = await withStream();
  expect(FakeSocket.made).toHaveLength(1);
  view.unmount();
  expect(FakeSocket.last().closed).toBe(true);
});

test('a 4401 pulls, so the app hears that the session is over, and the stream stays closed', async () => {
  vi.useFakeTimers();
  const { changes } = await withStream();
  changes.mockRejectedValueOnce(new ApiError(401, 'unauthorized', ''));
  await act(async () => FakeSocket.last().drop(4401));
  expect(changes).toHaveBeenCalledTimes(1);
  await act(() => vi.advanceTimersByTimeAsync(45_000));
  expect(FakeSocket.made).toHaveLength(1);
});

test('no 15 s refresh while the stream is open; the 60 s and visibility ones stay, and it is back when down', async () => {
  vi.useFakeTimers();
  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
  function Quick() {
    useQuickRefresh();
    return null;
  }
  const { changes } = await withStream(Quick);
  await act(async () => FakeSocket.last().open());
  await act(() => vi.advanceTimersByTimeAsync(60_000 - 1));
  expect(changes).not.toHaveBeenCalled();
  await act(() => vi.advanceTimersByTimeAsync(1));
  expect(changes).toHaveBeenCalledTimes(1);
  await act(async () => showPage('visible'));
  expect(changes).toHaveBeenCalledTimes(2);

  // The drop asks at once (F18), then every 15 s.
  await act(async () => FakeSocket.last().drop());
  expect(changes).toHaveBeenCalledTimes(3);
  await act(() => vi.advanceTimersByTimeAsync(QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(4);
});

test('a server that never answers gets one pull at a time, and one pull when it is back, not a backlog (I1)', async () => {
  vi.useFakeTimers();
  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
  const { changes, replica, at } = await withStream();
  await act(async () => FakeSocket.last().open());
  changes.mockRejectedValueOnce(new ApiError(0, 'offline', 'no answer'));
  await act(async () => FakeSocket.last().drop());
  expect(replica.offline()).toBe(true);
  // Now every request hangs.
  let answer: (page: ChangesPage) => void = () => {};
  changes.mockImplementation(() => new Promise<ChangesPage>((resolve) => (answer = resolve)));
  await act(() => vi.advanceTimersByTimeAsync(10 * OFFLINE_PROBE_MS));
  expect(changes).toHaveBeenCalledTimes(2);
  // Other asks meanwhile (a visible tab, the 60 s refresh) join the one queued: at most one more after it.
  await act(async () => showPage('visible'));
  await act(async () => showPage('visible'));
  await act(() => vi.advanceTimersByTimeAsync(60_000));
  changes.mockResolvedValue(at(10));
  await act(async () => answer(at(10)));
  await act(() => vi.advanceTimersByTimeAsync(0));
  expect(changes.mock.calls.length).toBeLessThanOrEqual(3);
  expect(replica.offline()).toBe(false);
});

describe('offline is said within 2 s and taken back within 2 s (F18)', () => {
  const offline = () => new ApiError(0, 'offline', 'no answer');

  test('a stream that ends asks the server at once: no answer puts the replica offline', async () => {
    vi.useFakeTimers();
    vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
    const { changes, replica } = await withStream();
    await act(async () => FakeSocket.last().open());
    changes.mockRejectedValue(offline());
    await act(async () => FakeSocket.last().drop());
    expect(changes).toHaveBeenCalledTimes(1);
    expect(replica.offline()).toBe(true);
  });

  test('while offline it asks every 2 s while visible, never while hidden; back, the stream opens at once', async () => {
    vi.useFakeTimers();
    let visibility: DocumentVisibilityState = 'visible';
    vi.spyOn(document, 'visibilityState', 'get').mockImplementation(() => visibility);
    const { changes, replica, at } = await withStream();
    await act(async () => FakeSocket.last().open());
    changes.mockRejectedValue(offline());
    await act(async () => FakeSocket.last().drop());
    expect(replica.offline()).toBe(true);
    const made = FakeSocket.made.length;

    visibility = 'hidden';
    await act(() => vi.advanceTimersByTimeAsync(10 * OFFLINE_PROBE_MS));
    // The stream's own tries go on; nothing is pulled while hidden.
    expect(changes).toHaveBeenCalledTimes(1);

    visibility = 'visible';
    await act(() => vi.advanceTimersByTimeAsync(OFFLINE_PROBE_MS));
    expect(changes).toHaveBeenCalledTimes(2);
    changes.mockResolvedValue(at(10));
    await act(() => vi.advanceTimersByTimeAsync(OFFLINE_PROBE_MS));
    expect(changes).toHaveBeenCalledTimes(3);
    expect(replica.offline()).toBe(false);
    expect(FakeSocket.made.length).toBeGreaterThan(made);
    expect(FakeSocket.last().closed).toBe(false);
    // Answered: no more probing.
    await act(() => vi.advanceTimersByTimeAsync(10 * OFFLINE_PROBE_MS));
    expect(changes).toHaveBeenCalledTimes(3);
  });
});

test.each([
  ['the tab is visible again', () => showPage('visible')],
  ['the browser is online again', () => window.dispatchEvent(new Event('online'))],
])('a stream that may be dead is opened anew when %s', async (_, wake) => {
  const { view } = await withStream();
  const first = FakeSocket.last();
  await act(async () => first.open());
  await act(async () => showPage('hidden'));
  expect(FakeSocket.made).toHaveLength(1);
  await act(async () => void wake());
  expect(first.closed).toBe(true);
  expect(FakeSocket.made).toHaveLength(2);
  view.unmount();
  expect(FakeSocket.last().closed).toBe(true);
  await act(async () => void wake());
  expect(FakeSocket.made).toHaveLength(2);
});

test('a session the server ended is not opened anew', async () => {
  await withStream();
  await act(async () => FakeSocket.last().drop(4401));
  await act(async () => void window.dispatchEvent(new Event('online')));
  expect(FakeSocket.made).toHaveLength(1);
});

test('after a failed pull the 15 s refresh runs until a pull succeeds, though the stream is open', async () => {
  vi.useFakeTimers();
  vi.spyOn(document, 'visibilityState', 'get').mockReturnValue('visible');
  function Quick() {
    useQuickRefresh();
    return null;
  }
  const { changes, send } = await withStream(Quick);
  await act(async () => FakeSocket.last().open());
  changes.mockRejectedValueOnce(new ApiError(0, 'offline', ''));
  await send(11);
  expect(changes).toHaveBeenCalledTimes(1);
  await act(() => vi.advanceTimersByTimeAsync(QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(2);
  await act(() => vi.advanceTimersByTimeAsync(2 * QUICK_REFRESH_MS));
  expect(changes).toHaveBeenCalledTimes(2);
});

describe('the shown live state', () => {
  const DB = 'a'.repeat(32);
  const session = (endsAtMs: number) => ({
    id: '5'.repeat(32),
    twins: [],
    routine_id: null,
    variant: null,
    started_at_ms: endsAtMs - 7_200_000,
    ends_at_ms: endsAtMs,
    last_set: { id: '7'.repeat(32), exercise_id: 'e'.repeat(32), logged_at_ms: endsAtMs - 7_200_000 },
    rest: null,
    next: null,
  });
  const live = (changeNo: number, endsAtMs: number, dbId = DB) => ({
    type: 'live',
    db_id: dbId,
    change_no: changeNo,
    server_time_ms: 1,
    session: session(endsAtMs),
  });

  async function shown() {
    const { replica } = await withStream();
    const wrapper = ({ children }: { children: ReactNode }) => (
      <ReplicaProvider replica={replica}>{children}</ReplicaProvider>
    );
    const hook = renderHook(() => ({ shown: useShownLiveState(), running: useRunningSession() }), { wrapper });
    const socket = FakeSocket.last();
    return { hook, socket };
  }

  test("shown state: the live state online, the page's own offline", async () => {
    const { hook, socket } = await shown();
    expect(hook.result.current.shown).toEqual({ session: null, online: false });
    const endsAtMs = Date.now() + 3_600_000;
    await act(async () => {
      socket.open();
      socket.send(live(11, endsAtMs));
    });
    expect(hook.result.current.shown.online).toBe(true);
    expect(hook.result.current.shown.session?.id).toBe('5'.repeat(32));
    await act(async () => socket.drop());
    expect(hook.result.current.shown).toEqual({ session: null, online: false });
  });

  test('a live message of another db_id is ignored', async () => {
    const { hook, socket } = await shown();
    await act(async () => {
      socket.open();
      socket.send(live(11, Date.now() + 3_600_000, 'f'.repeat(32)));
    });
    expect(hook.result.current.shown).toEqual({ session: null, online: false });
  });

  test('the pill ends at endsAt by server time', async () => {
    vi.useFakeTimers({ now: 1_800_000_000_000, toFake: ['Date', 'setTimeout', 'clearTimeout'] });
    const { hook, socket } = await shown();
    await act(async () => {
      socket.open();
      socket.send(live(11, Date.now() + 5_000));
    });
    expect(hook.result.current.running).toMatchObject({ sessionId: '5'.repeat(32), endsAtMs: Date.now() + 5_000 });
    await act(async () => vi.advanceTimersByTimeAsync(5_000));
    expect(hook.result.current.running).toBe(null);
  });
});

test('a live message that comes while an outbox batch is in flight waits for its reply (no write counted twice)', async () => {
  const DB = 'a'.repeat(32);
  let answer!: () => void;
  const writeRecords = vi.fn(
    (writes: WebWrite[]) =>
      new Promise((resolve) => {
        answer = () =>
          resolve({
            records: writes.map((w) => ({ ...w, changed_at_ms: 1, approx: false, writer: 'w', change_no: 11 })),
            db_id: DB,
          });
      }),
  );
  const changes = vi.fn(() => Promise.resolve({ ...handle('Bar'), next: 10 }));
  const replica = new Replica({ changes, writeRecords } as unknown as ApiClient);
  await replica.load();
  const wrapper = ({ children }: { children: ReactNode }) => (
    <ReplicaProvider replica={replica}>{children}</ReplicaProvider>
  );
  const hook = renderHook(() => ({ shown: useShownLiveState(), outbox: useOutbox() }), { wrapper });
  const socket = FakeSocket.last();
  await act(async () => socket.open());
  const change = { session_id: '5'.repeat(32), set_id: '7'.repeat(32), add_ms: 60_000 };
  await act(async () => {
    await hook.result.current.outbox.enqueue([{ id: 'c'.repeat(32), kind: 'rest_change', patch: change }]);
  });
  expect(writeRecords).toHaveBeenCalledTimes(1);
  // The server's message for change 11 (it holds the write) lands before the write's reply.
  const session = {
    id: '5'.repeat(32),
    twins: [],
    routine_id: null,
    variant: null,
    started_at_ms: Date.now() - 60_000,
    ends_at_ms: Date.now() + 3_600_000,
    last_set: { id: '7'.repeat(32), exercise_id: 'e'.repeat(32), logged_at_ms: Date.now() - 60_000 },
    rest: { set_id: '7'.repeat(32), ends_at_ms: Date.now() + 90_000, total_ms: 150_000 },
    next: null,
  };
  await act(async () => socket.send({ type: 'live', db_id: DB, change_no: 11, server_time_ms: 1, session }));
  expect(hook.result.current.shown.online).toBe(false);
  await act(async () => {
    answer();
    await hook.result.current.outbox.flush();
  });
  await waitFor(() => expect(hook.result.current.shown.online).toBe(true));
  expect(hook.result.current.shown.session?.rest?.endsAtMs).toBe(session.rest.ends_at_ms);
});
