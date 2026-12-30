import { act, cleanup, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi, session } from '../../test/fakeApi';
import { ApiError, type ApiClient } from '../api/client';
import { SbProvider } from '../ds';
import { memoryStore } from '../model/localStore';
import { Replica } from '../model/replica';
import { loggedOut, logoutPending } from '../model/sessionMarks';
import { AuthGate } from './AuthGate';
import { AppServicesProvider } from './context';
import { copy } from './copy';

function open(api: ApiClient, store = memoryStore()) {
  const listeners = new Set<() => void>();
  const onSessionLost = (listener: () => void) => {
    listeners.add(listener);
    return () => {
      listeners.delete(listener);
    };
  };
  const loseSession = () => act(() => listeners.forEach((listener) => listener()));
  const replica = new Replica(api, { store });
  render(
    <SbProvider>
      <AppServicesProvider api={api}>
        <AuthGate replica={replica} onSessionLost={onSessionLost} />
      </AppServicesProvider>
    </SbProvider>,
  );
  return { user: userEvent.setup(), loseSession, replica };
}

const heading = (name: string) => screen.findByRole('heading', { level: 1, name });
const unauthorized = () => Promise.reject(new ApiError(401, 'unauthorized', 'no'));

afterEach(() => history.replaceState(null, '', '/'));

test('a server without an account asks for the first one', async () => {
  const api = fakeApi({ setupStatus: () => Promise.resolve({ needs_setup: true }) });
  open(api);
  expect(await heading(copy.login.firstAccount)).toBeInTheDocument();
  expect(api.me).not.toHaveBeenCalled();
});

test('no session: the login, then the app with the records loaded', async () => {
  const api = fakeApi({ me: unauthorized });
  const { user } = open(api);
  await heading(copy.login.title);
  expect(api.changes).not.toHaveBeenCalled();
  await user.type(screen.getByLabelText(copy.login.username), 'alex');
  await user.type(screen.getByLabelText(copy.login.password), 'secret1{Enter}');
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
  expect(api.changes).toHaveBeenCalledWith(0, 500);
});

test('a live session opens the app, and LOG OUT leads back to the login', async () => {
  history.replaceState(null, '', '/stats');
  const api = fakeApi();
  const { user } = open(api);
  await heading(copy.nav.stats);
  await user.click(screen.getByRole('button', { name: copy.frame.logOut }));
  expect(await heading(copy.login.title)).toBeInTheDocument();
  expect(api.logout).toHaveBeenCalled();
  expect(location.pathname).toBe('/');
});

test('a session that ends goes back to the login', async () => {
  const { loseSession } = open(fakeApi());
  await heading(copy.nav.dashboard);
  loseSession();
  expect(await heading(copy.login.title)).toBeInTheDocument();
});

test('a session lost while the records load stays at the login', async () => {
  let fail = () => {};
  const changes = () =>
    new Promise<never>((_, reject) => {
      fail = () => reject(new ApiError(401, 'unauthorized', 'no'));
    });
  const api = fakeApi({ changes });
  const { loseSession } = open(api);
  await vi.waitFor(() => expect(api.changes).toHaveBeenCalled());
  loseSession();
  await act(async () => fail());
  expect(await heading(copy.login.title)).toBeInTheDocument();
});

test('no answer at start: says so, and RETRY tries again', async () => {
  const setupStatus = vi
    .fn<ApiClient['setupStatus']>()
    .mockRejectedValueOnce(new ApiError(0, 'offline', 'no'))
    .mockResolvedValue({ needs_setup: false });
  const { user } = open(fakeApi({ setupStatus }));
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  await user.click(screen.getByRole('button', { name: copy.banner.retry }));
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
});

const record = {
  id: '1'.repeat(32),
  kind: 'weight_chip',
  changed_at_ms: 1,
  approx: false,
  writer: 'd'.repeat(32),
  hidden: false,
  data: { weight_g: 1000, count: 2 },
  change_no: 1,
};

async function logInAgain(user: ReturnType<typeof userEvent.setup>) {
  await user.type(screen.getByLabelText(copy.login.username), 'alex');
  await user.type(screen.getByLabelText(copy.login.password), 'secret1{Enter}');
}

test.each(['LOG OUT', 'a lost session'])('%s forgets the records; the next login pulls from scratch', async (how) => {
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce({ records: [record], next: 1, more: false, db_id: 'd' })
    .mockRejectedValue(new ApiError(0, 'offline', 'no'));
  const { user, loseSession, replica } = open(fakeApi({ changes }));
  await heading(copy.nav.dashboard);
  expect(replica.snapshot().plates).toHaveLength(1);
  if (how === 'LOG OUT') await user.click(screen.getByRole('button', { name: copy.frame.logOut }));
  else loseSession();
  await heading(copy.login.title);
  expect(replica.snapshot().plates).toEqual([]);
  // Even with no answer now, nothing of the last session is shown.
  await logInAgain(user);
  await heading(copy.nav.dashboard);
  expect(changes.mock.calls.at(-1)).toEqual([0, 500]);
  expect(replica.snapshot().plates).toEqual([]);
});

test('signed out on a page: the login, then that page', async () => {
  history.replaceState(null, '', '/stats');
  const { user } = open(fakeApi({ me: unauthorized }));
  await heading(copy.login.title);
  await logInAgain(user);
  expect(await heading(copy.nav.stats)).toBeInTheDocument();
  expect(location.pathname).toBe('/stats');
});

test('the first account opens the app', async () => {
  const { user } = open(fakeApi({ setupStatus: () => Promise.resolve({ needs_setup: true }) }));
  await heading(copy.login.firstAccount);
  await user.type(screen.getByLabelText(copy.login.setupToken), 'test-setup-token-0001');
  await logInAgain(user);
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
});

test('a first account made meanwhile: the login says so', async () => {
  const { user } = open(
    fakeApi({
      setupStatus: () => Promise.resolve({ needs_setup: true }),
      setup: () => Promise.reject(new ApiError(409, 'already_set_up', 'no')),
    }),
  );
  await heading(copy.login.firstAccount);
  // The setup token too: FIRST ACCOUNT sends nothing with an empty field.
  await user.type(screen.getByLabelText(copy.login.setupToken), 'test-setup-token-0001');
  await logInAgain(user);
  await heading(copy.login.title);
  expect(screen.getByRole('alert')).toHaveTextContent(copy.login.alreadySetUp);
});

/** `left`: how long the cached session still has. */
async function cachedStore(left = 60_000) {
  const store = memoryStore();
  const sessionExpiresAtMs = Date.now() + left;
  const meta = { cursor: 1, dbId: 'd', serverOffsetMs: null, username: 'alex', sessionExpiresAtMs };
  await store.savePage([record], meta, 0);
  return store;
}

const offline = () => Promise.reject(new ApiError(0, 'offline', 'no'));

test('server unreachable with a cached replica opens the app offline', async () => {
  const api = fakeApi({ setupStatus: offline, changes: offline });
  const { replica } = open(api, await cachedStore());
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(replica.snapshot().plates).toHaveLength(1);
  expect(screen.getByText('alex')).toBeInTheDocument();
});

test('without a cache it shows the unreached screen as now', async () => {
  const api = fakeApi({ setupStatus: offline });
  open(api);
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(screen.getByRole('heading', { level: 1, name: copy.brand })).toBeInTheDocument();
  expect(api.changes).not.toHaveBeenCalled();
});

test('a live session with a cache opens at once, while the pull is under way', async () => {
  const api = fakeApi({ changes: () => new Promise<never>(() => {}) });
  open(api, await cachedStore());
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
  expect(api.changes).toHaveBeenCalledWith(1, 500);
});

test('a session over when the server is reached again leads to the login', async () => {
  const store = await cachedStore();
  const api = fakeApi({ me: unauthorized });
  open(api, store);
  await heading(copy.login.title);
  expect(await store.loadReplica()).toEqual({ records: [], meta: null });
});

const waiting = { id: 'x', kind: 'set' as const, patch: {}, rev: 1, queuedAtMs: 1 };
const erased = { records: [], meta: null };
const logOutButton = () => screen.getByRole('button', { name: copy.frame.logOut });
const asking = () => screen.queryByRole('alertdialog');
const inDialog = (name: string) => within(screen.getByRole('alertdialog')).getByRole('button', { name });
/** The server away, so what waits keeps waiting. */
const unsent = { writeRecords: offline };

/** LOG OUT while writes wait: it asks first. */
async function logOutWaiting(user: ReturnType<typeof userEvent.setup>) {
  await screen.findByText(/waiting on this browser/);
  await user.click(logOutButton());
  await user.click(inDialog('LOG OUT'));
}

test('LOG OUT with 3 waiting asks first', async () => {
  const store = await cachedStore();
  for (const id of ['x', 'y', 'z']) await store.putPending({ ...waiting, id });
  const api = fakeApi(unsent);
  const { user } = open(api, store);
  await screen.findByText(/3 waiting on this browser/);
  await user.click(logOutButton());
  expect(asking()).toHaveAccessibleName('Log out with 3 waiting?');
  // A memory store: what waits goes with the tab.
  expect(asking()).toHaveAccessibleDescription(copy.frame.logOutKeptInTab);
  await user.click(inDialog('CANCEL'));
  expect(asking()).not.toBeInTheDocument();
  expect(screen.getByRole('heading', { level: 1, name: copy.nav.dashboard })).toBeInTheDocument();
  expect(api.logout).not.toHaveBeenCalled();
  expect(logoutPending.isSet()).toBe(false);
  await logOutWaiting(user);
  await heading(copy.login.title);
  expect(api.logout).toHaveBeenCalled();
});

test('LOG OUT keeps the outbox and erases the replica cache', async () => {
  const store = await cachedStore();
  await store.putPending(waiting);
  const { user } = open(fakeApi(unsent), store);
  await heading(copy.nav.dashboard);
  await logOutWaiting(user);
  await heading(copy.login.title);
  expect(await store.loadReplica()).toEqual(erased);
  expect(await store.outbox()).toEqual([waiting]);
  expect(logoutPending.isSet()).toBe(false);
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('a LOG OUT the server never got logs out here, and is sent at the next start', async () => {
  history.replaceState(null, '', '/stats');
  const store = await cachedStore();
  await store.putPending(waiting);
  const first = open(fakeApi({ ...unsent, logout: offline }), store);
  await heading(copy.nav.stats);
  await logOutWaiting(first.user);
  await heading(copy.login.title);
  expect(location.pathname).toBe('/');
  expect(await store.loadReplica()).toEqual(erased);
  expect(await store.outbox()).toEqual([waiting]);
  expect(logoutPending.isSet()).toBe(true);
  cleanup();

  // Still no server: the login, and the old cookie is not tried.
  const still = fakeApi({ logout: offline });
  open(still, store);
  await heading(copy.login.title);
  expect(still.logout).toHaveBeenCalledTimes(1);
  expect(still.me).not.toHaveBeenCalled();
  cleanup();

  const back = fakeApi({ me: unauthorized });
  open(back, store);
  await heading(copy.login.title);
  await vi.waitFor(() => expect(back.me).toHaveBeenCalled());
  expect(back.logout).toHaveBeenCalledBefore(vi.mocked(back.setupStatus));
  expect(logoutPending.isSet()).toBe(false);
});

test('a login sends the pending logout first', async () => {
  logoutPending.set();
  const logout = vi.fn<ApiClient['logout']>().mockRejectedValueOnce(new ApiError(0, 'offline', 'no')).mockResolvedValue();
  const api = fakeApi({ logout });
  const { user } = open(api);
  await heading(copy.login.title);
  await logInAgain(user);
  await heading(copy.nav.dashboard);
  expect(logout).toHaveBeenCalledTimes(2);
  expect(logout.mock.invocationCallOrder[1]).toBeLessThan(vi.mocked(api.login).mock.invocationCallOrder[0]!);
  expect(logoutPending.isSet()).toBe(false);
});

test('an erase that fails is said on the login, and the next start does not show the cache', async () => {
  const store = await cachedStore();
  await store.putPending(waiting);
  vi.spyOn(store, 'clearReplica').mockRejectedValue(new Error('broken'));
  const { user } = open(fakeApi(unsent), store);
  await heading(copy.nav.dashboard);
  await logOutWaiting(user);
  await heading(copy.login.title);
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.login.eraseFailed);
  expect(loggedOut.isSet()).toBe(true);
  cleanup();

  const { replica } = open(fakeApi({ setupStatus: offline }), store);
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(screen.getByRole('heading', { level: 1, name: copy.brand })).toBeInTheDocument();
  expect(replica.snapshot().plates).toEqual([]);
  expect(await store.outbox()).toEqual([waiting]);
});

test('without the server a cache whose session has ended is erased, not shown', async () => {
  const store = await cachedStore(-60_000);
  await store.putPending(waiting);
  open(fakeApi({ setupStatus: offline }), store);
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(screen.getByRole('heading', { level: 1, name: copy.brand })).toBeInTheDocument();
  expect(await store.loadReplica()).toEqual(erased);
  expect(await store.outbox()).toEqual([waiting]);
});

test('without the server a cache whose session is still on opens the app', async () => {
  open(fakeApi({ setupStatus: offline, changes: offline }), await cachedStore());
  expect(await heading(copy.nav.dashboard)).toBeInTheDocument();
});

test.each(['me', 'login'])('the end of the session %s gives is cached', async (how) => {
  const expires_at_ms = Date.now() + 5_000;
  const reply = () => Promise.resolve({ username: 'alex', expires_at_ms });
  const store = memoryStore();
  const { user } = open(fakeApi(how === 'me' ? { me: reply } : { me: unauthorized, login: reply }), store);
  if (how === 'login') {
    await heading(copy.login.title);
    await logInAgain(user);
  }
  await heading(copy.nav.dashboard);
  await vi.waitFor(async () => expect((await store.loadReplica()).meta?.sessionExpiresAtMs).toBe(expires_at_ms));
});

test('a LOG OUT asked for while the session is looked up is sent, and the app is not entered', async () => {
  let answer: () => void = () => {};
  const me = vi.fn<ApiClient['me']>(() => new Promise((resolve) => (answer = () => resolve(session('alex')))));
  const api = fakeApi({ me, logout: offline });
  open(api, await cachedStore());
  await vi.waitFor(() => expect(me).toHaveBeenCalled());
  // Another tab's LOG OUT, not yet at the server.
  logoutPending.set();
  await act(async () => answer());
  await heading(copy.login.title);
  expect(api.logout).toHaveBeenCalled();
  expect(api.changes).not.toHaveBeenCalled();
  expect(logoutPending.isSet()).toBe(true);
});

test('a login clears a logout the server never took', async () => {
  logoutPending.set();
  const { user } = open(fakeApi({ logout: offline }));
  await heading(copy.login.title);
  await logInAgain(user);
  await heading(copy.nav.dashboard);
  expect(logoutPending.isSet()).toBe(false);
});

test('the line about a failed erase does not come back with the next LOG OUT', async () => {
  const store = await cachedStore();
  const clear = vi.spyOn(store, 'clearReplica').mockRejectedValue(new Error('broken'));
  const { user } = open(fakeApi(), store);
  await heading(copy.nav.dashboard);
  await user.click(logOutButton());
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.login.eraseFailed);
  clear.mockRestore();
  await logInAgain(user);
  await heading(copy.nav.dashboard);
  // This erase has not finished yet.
  vi.spyOn(store, 'clearReplica').mockReturnValue(new Promise(() => {}));
  await user.click(logOutButton());
  await heading(copy.login.title);
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('the next login sends the outbox', async () => {
  const store = await cachedStore();
  await store.putPending(waiting);
  const writeRecords = vi.fn<ApiClient['writeRecords']>().mockRejectedValue(new ApiError(0, 'offline', 'no'));
  const { user } = open(fakeApi({ writeRecords }), store);
  await heading(copy.nav.dashboard);
  await logOutWaiting(user);
  await heading(copy.login.title);
  writeRecords.mockReset().mockImplementation((writes) =>
    Promise.resolve({
      records: writes.map(({ id, kind, hidden, data }) => ({ ...record, id, kind, hidden, data, change_no: 2 })),
      db_id: 'd',
    }),
  );
  await logInAgain(user);
  await heading(copy.nav.dashboard);
  await vi.waitFor(async () => expect(await store.outbox()).toEqual([]));
  expect(writeRecords).toHaveBeenCalledWith([expect.objectContaining({ id: 'x', kind: 'set' })]);
});
