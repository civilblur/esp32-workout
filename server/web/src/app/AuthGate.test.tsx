import { act, render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../test/fakeApi';
import { ApiError, type ApiClient } from '../api/client';
import { SbProvider } from '../ds';
import { memoryStore } from '../model/localStore';
import { Replica } from '../model/replica';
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

test('a logout the server never got keeps the app, and says why', async () => {
  const offline = new ApiError(0, 'offline', 'no');
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce({ records: [], next: 0, more: false, db_id: 'd' })
    .mockRejectedValue(offline);
  const { user } = open(fakeApi({ logout: () => Promise.reject(offline), changes }));
  await heading(copy.nav.dashboard);
  await user.click(screen.getByRole('button', { name: copy.frame.logOut }));
  expect(await screen.findByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(screen.getByRole('heading', { level: 1, name: copy.nav.dashboard })).toBeInTheDocument();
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
  await logInAgain(user);
  await heading(copy.login.title);
  expect(screen.getByRole('alert')).toHaveTextContent(copy.login.alreadySetUp);
});

async function cachedStore() {
  const store = memoryStore();
  await store.savePage([record], { cursor: 1, dbId: 'd', serverOffsetMs: null, username: 'alex' });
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
