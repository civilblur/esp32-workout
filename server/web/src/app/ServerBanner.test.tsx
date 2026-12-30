import { act, render, screen } from '@testing-library/react';

import { fakeApi } from '../../test/fakeApi';
import { ApiError, type ApiClient } from '../api/client';
import { SbProvider } from '../ds';
import { memoryStore } from '../model/localStore';
import { Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
import { copy } from './copy';
import { ListFailed } from './pages/settings/parts';
import { ServerBanner, useServerBack } from './ServerBanner';

const offline = () => Promise.reject(new ApiError(0, 'offline', 'no'));

const writes = (n: number) =>
  Array.from({ length: n }, (_, i) => ({ id: String(i + 1).padStart(32, '0'), kind: 'set' as const, patch: {} }));

async function open({ waiting = 0, refused = 0, durable = false, api = {} as Partial<ApiClient> } = {}) {
  const store = { ...memoryStore(), durable };
  for (let i = 0; i < refused; i++) {
    const write = { id: `r${i}`, kind: 'set' as const, patch: {}, rev: 1, queuedAtMs: 1 };
    await store.refuse({ ...write, error: 'invalid_record', detail: 'bad_set', refusedAtMs: 1 });
  }
  await store.mergePending(writes(waiting), 1);
  const replica = new Replica(fakeApi(api), { store });
  await replica.load().catch(() => {});
  render(
    <SbProvider>
      <ReplicaProvider replica={replica}>
        <ServerBanner />
      </ReplicaProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { replica };
}

const retry = () => screen.queryByRole('button', { name: 'RETRY' });

test('offline with 3 waiting says how many', async () => {
  await open({ waiting: 3, api: { changes: offline, writeRecords: offline } });
  expect(screen.getByRole('alert')).toHaveTextContent('Offline: 3 changes waiting. Keep this page open until they are sent.');
  expect(retry()).toBeInTheDocument();
});

test('offline with none waiting says it as before', async () => {
  await open({ api: { changes: offline } });
  expect(screen.getByRole('alert').textContent).toBe("Can't reach the server.");
});

test('a send the server does not answer puts the banner up at once', async () => {
  await open({ waiting: 3, api: { writeRecords: offline } });
  expect(screen.getByRole('alert')).toHaveTextContent('Offline: 3 changes waiting. Keep this page open until they are sent.');
});

test('a refused write is said while the server is reached, without RETRY', async () => {
  await open({ refused: 1 });
  expect(screen.getByRole('alert')).toHaveTextContent('1 refused by the server, kept on this browser.');
  expect(retry()).not.toBeInTheDocument();
});

test('offline with a refused write says both', async () => {
  await open({ refused: 2, api: { changes: offline } });
  const [first, second] = screen.getAllByRole('alert');
  expect(first).toHaveTextContent("Can't reach the server.");
  expect(second).toHaveTextContent('2 refused by the server, kept on this browser.');
});

test('reached and nothing refused: no banner', async () => {
  await open();
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

/** The first send gets no answer; the next one, made when the browser is back online, gets `then`. */
async function sendTwice(then: ApiClient['writeRecords']) {
  const writeRecords = vi.fn(then).mockImplementationOnce(offline);
  await open({ waiting: 1, api: { writeRecords } });
  expect(screen.getByRole('alert')).toHaveTextContent('Offline: 1 change waiting. Keep this page open until it is sent.');
  await act(async () => void window.dispatchEvent(new Event('online')));
}

test('a later send that succeeds takes the banner down', async () => {
  await sendTwice((sent) =>
    Promise.resolve({
      records: sent.map((w) => ({ ...w, change_no: 1, changed_at_ms: 1, approx: false, writer: 'w' })),
      db_id: 'd'.repeat(32),
    }),
  );
  await vi.waitFor(() => expect(screen.queryByRole('alert')).not.toBeInTheDocument());
});

test.each([
  [422, 0],
  [413, undefined],
])('a later send answered %i leaves only the refused line', async (status, index) => {
  await sendTwice(() => Promise.reject(new ApiError(status, 'refused', 'no', index)));
  await vi.waitFor(() =>
    expect(screen.getByRole('alert').textContent).toBe('1 refused by the server, kept on this browser.'),
  );
});

test("RETRY stays in the pages' content column", async () => {
  await open({ api: { changes: offline } });
  expect(retry()!.closest('.max-w-sb-page')).toHaveClass('mx-auto', 'w-full');
});

describe('reload and close while writes wait (F03)', () => {
  const unload = () => {
    const event = new Event('beforeunload', { cancelable: true });
    window.dispatchEvent(event);
    return event.defaultPrevented;
  };
  afterEach(() => {
    delete (navigator as { serviceWorker?: unknown }).serviceWorker;
  });

  test('over plain HTTP the browser asks first while one waits, and the banner says to keep the page open', async () => {
    const { replica } = await open({ waiting: 1, api: { changes: offline, writeRecords: offline } });
    expect(unload()).toBe(true);
    expect(screen.getByRole('alert').textContent).toBe(
      'Offline: 1 change waiting. Keep this page open until it is sent.',
    );
    // Sent: nothing to ask about.
    replica.api.writeRecords = () => Promise.resolve({ records: [], db_id: 'd' });
    await act(async () => void window.dispatchEvent(new Event('online')));
    expect(unload()).toBe(false);
  });

  test('nothing waiting: no question', async () => {
    await open({ api: { changes: offline } });
    expect(unload()).toBe(false);
  });

  test('a page the worker serves and keeps, the outbox on disk, opens again without the server: no question', async () => {
    Object.defineProperty(navigator, 'serviceWorker', { value: { controller: {} }, configurable: true });
    vi.stubGlobal('caches', { match: () => Promise.resolve(new Response('')) });
    await open({ waiting: 1, durable: true, api: { changes: offline, writeRecords: offline } });
    await act(async () => {});
    expect(unload()).toBe(false);
    expect(screen.getByRole('alert').textContent).toBe("Can't reach the server. 1 waiting on this browser.");
    vi.unstubAllGlobals();
  });

  test('a page the worker serves but has not kept yet (the second load) still asks first (review M8)', async () => {
    Object.defineProperty(navigator, 'serviceWorker', { value: { controller: {} }, configurable: true });
    // The page is kept, its script not yet.
    const match = (url: string) => Promise.resolve(url === '/index.html' ? new Response('') : undefined);
    vi.stubGlobal('caches', { match });
    const script = document.createElement('script');
    script.type = 'module';
    script.src = '/assets/index-1.js';
    document.head.append(script);
    await open({ waiting: 1, durable: true, api: { changes: offline, writeRecords: offline } });
    await act(async () => {});
    expect(unload()).toBe(true);
    expect(screen.getByRole('alert').textContent).toBe(
      'Offline: 1 change waiting. Keep this page open until it is sent.',
    );
    script.remove();
    vi.unstubAllGlobals();
  });
});

describe('parts that read the server on their own (UX review of wave A)', () => {
  test('read again when the server is back, and say nothing of their failure while the banner is up', async () => {
    let down = true;
    const changes = () =>
      down ? offline() : Promise.resolve({ records: [], next: 1, more: false, db_id: 'd' });
    const { replica } = await open({ api: { changes } });
    await act(() => replica.refresh().catch(() => {}));
    const back = vi.fn();
    function Part() {
      useServerBack(back);
      return <ListFailed onRetry={() => {}} />;
    }
    render(
      <SbProvider>
        <ReplicaProvider replica={replica}>
          <Part />
        </ReplicaProvider>
      </SbProvider>,
    );
    expect(screen.queryByText(copy.load.failed)).not.toBeInTheDocument();
    expect(back).not.toHaveBeenCalled();
    down = false;
    await act(() => replica.refresh());
    expect(back).toHaveBeenCalledTimes(1);
    expect(screen.getByText(copy.load.failed)).toBeInTheDocument();
  });
});
