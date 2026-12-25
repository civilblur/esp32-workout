import { act, render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../test/fakeApi';
import { ApiError, type ApiClient } from '../api/client';
import { SbProvider } from '../ds';
import { Replica } from '../model/replica';
import { AuthGate } from './AuthGate';
import { AppServicesProvider } from './context';
import { copy } from './copy';

function open(api: ApiClient) {
  const listeners = new Set<() => void>();
  const onSessionLost = (listener: () => void) => {
    listeners.add(listener);
    return () => {
      listeners.delete(listener);
    };
  };
  const loseSession = () => act(() => listeners.forEach((listener) => listener()));
  render(
    <SbProvider>
      <AppServicesProvider api={api}>
        <AuthGate replica={new Replica(api)} onSessionLost={onSessionLost} />
      </AppServicesProvider>
    </SbProvider>,
  );
  return { user: userEvent.setup(), loseSession };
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
