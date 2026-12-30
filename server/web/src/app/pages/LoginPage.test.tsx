import { render, screen } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../../test/fakeApi';
import { ApiError, type ApiClient } from '../../api/client';
import { SbProvider } from '../../ds';
import { AppServicesProvider } from '../context';
import { copy } from '../copy';
import { checkNewAccount, LoginPage } from './LoginPage';

const text = copy.login;

function open(mode: 'login' | 'setup', api: ApiClient) {
  const onSignedIn = vi.fn();
  const onAlreadySetUp = vi.fn();
  render(
    <SbProvider>
      <AppServicesProvider api={api}>
        <LoginPage mode={mode} onSignedIn={onSignedIn} onAlreadySetUp={onAlreadySetUp} />
      </AppServicesProvider>
    </SbProvider>,
  );
  return { user: userEvent.setup(), onSignedIn, onAlreadySetUp };
}

const username = () => screen.getByLabelText(text.username);
const password = () => screen.getByLabelText(text.password);
const token = () => screen.getByLabelText(text.setupToken);

async function logIn(user: ReturnType<typeof userEvent.setup>) {
  await user.type(username(), 'alex');
  await user.type(password(), 'secret1');
  await user.click(screen.getByRole('button', { name: text.logIn }));
}

const failing = (status: number, code: string) =>
  fakeApi({ login: () => Promise.reject(new ApiError(status, code, 'no')) });

test('logs in with what was typed', async () => {
  const api = fakeApi();
  const { user, onSignedIn } = open('login', api);
  expect(screen.getByRole('heading', { level: 1, name: text.title })).toBeInTheDocument();
  expect(screen.queryByLabelText(text.setupToken)).not.toBeInTheDocument();
  expect(username()).toHaveAttribute('autocomplete', 'username');
  expect(password()).toHaveAttribute('autocomplete', 'current-password');
  expect(password()).toHaveAttribute('type', 'password');
  await logIn(user);
  expect(api.login).toHaveBeenCalledWith({ username: 'alex', password: 'secret1' });
  expect(onSignedIn).toHaveBeenCalledWith(expect.objectContaining({ username: 'alex' }));
  expect(password()).toHaveValue('');
});

test('the form never puts what was typed in the address', () => {
  open('login', fakeApi());
  expect(password().closest('form')).toHaveAttribute('method', 'post');
});

test('Enter sends the form', async () => {
  const api = fakeApi();
  const { user } = open('login', api);
  await user.type(username(), 'alex');
  await user.type(password(), 'secret1{Enter}');
  expect(api.login).toHaveBeenCalledTimes(1);
});

test('one try at a time', async () => {
  const api = fakeApi({ login: () => new Promise(() => {}) });
  const { user } = open('login', api);
  await logIn(user);
  await user.type(password(), '{Enter}');
  expect(api.login).toHaveBeenCalledTimes(1);
  expect(screen.getByRole('button', { name: text.logIn })).toHaveAttribute('aria-busy', 'true');
});

test('a wrong password shows the message and clears the field', async () => {
  const { user, onSignedIn } = open('login', failing(401, 'bad_login'));
  await logIn(user);
  expect(await screen.findByRole('alert')).toHaveTextContent(text.wrongLogin);
  expect(password()).toHaveValue('');
  expect(password()).toBeInvalid();
  expect(password()).toHaveAccessibleDescription(text.wrongLogin);
  expect(username()).toHaveValue('alex');
  expect(password()).toHaveFocus();
  expect(onSignedIn).not.toHaveBeenCalled();
});

test.each([
  [429, 'rate_limited', text.rateLimited],
  [503, 'busy', text.busy],
  [0, 'offline', text.offline],
])('%i %s is said, without marking a field', async (status, code, message) => {
  const { user } = open('login', failing(status, code));
  await logIn(user);
  const alert = await screen.findByRole('alert');
  expect(alert).toHaveTextContent(message);
  expect(alert).not.toHaveAttribute('data-code');
  expect(password()).not.toBeInvalid();
  expect(password()).toHaveValue('');
});

test('an unknown code reads as offline and is kept for the review', async () => {
  const { user } = open('login', failing(500, 'internal'));
  await logIn(user);
  const alert = await screen.findByRole('alert');
  expect(alert).toHaveTextContent(text.offline);
  expect(alert).toHaveAttribute('data-code', 'internal');
});

test('a busy server can be tried again', async () => {
  const login = vi
    .fn<ApiClient['login']>()
    .mockRejectedValueOnce(new ApiError(503, 'busy', 'no'))
    .mockResolvedValue({ username: 'alex' });
  const { user, onSignedIn } = open('login', fakeApi({ login }));
  await logIn(user);
  await screen.findByRole('alert');
  await user.type(password(), 'secret1{Enter}');
  expect(onSignedIn).toHaveBeenCalledWith(expect.objectContaining({ username: 'alex' }));
});

async function createAccount(user: ReturnType<typeof userEvent.setup>) {
  await user.type(username(), 'alex');
  await user.type(password(), 'secret1');
  await user.type(token(), 'test-setup-token-0001');
  await user.click(screen.getByRole('button', { name: text.createAccount }));
}

test('first account asks for the setup token and sends it', async () => {
  const api = fakeApi();
  const { user, onSignedIn } = open('setup', api);
  expect(screen.getByRole('heading', { level: 1, name: text.firstAccount })).toBeInTheDocument();
  expect(password()).toHaveAttribute('autocomplete', 'new-password');
  expect(token()).toHaveAccessibleDescription(text.setupTokenHint);
  await createAccount(user);
  expect(api.setup).toHaveBeenCalledWith({
    username: 'alex',
    password: 'secret1',
    setup_token: 'test-setup-token-0001',
  });
  expect(onSignedIn).toHaveBeenCalledWith(expect.objectContaining({ username: 'alex' }));
});

test.each([
  ['bad_setup_token', text.wrongSetupToken, token],
  ['bad_username', text.badUsername, username],
  ['bad_password', text.badPassword, password],
])('%s marks its field', async (code, message, field) => {
  const api = fakeApi({ setup: () => Promise.reject(new ApiError(422, code, 'no')) });
  const { user } = open('setup', api);
  await createAccount(user);
  expect(await screen.findByRole('alert')).toHaveTextContent(message);
  expect(field()).toBeInvalid();
  expect(field()).toHaveFocus();
  expect(password()).toHaveValue('');
});

test('first account: every empty or wrong field is said at once, before anything is sent (walk F19)', async () => {
  const api = fakeApi();
  const { user } = open('setup', api);
  // The rules show from the start, under their fields.
  expect(username()).toHaveAccessibleDescription(text.usernameHelp);
  expect(password()).toHaveAccessibleDescription(text.passwordHelp);
  await user.click(screen.getByRole('button', { name: text.createAccount }));
  const alerts = (await screen.findAllByRole('alert')).map((alert) => alert.textContent);
  expect(alerts).toEqual(expect.arrayContaining([text.enterUsername, text.enterPassword, text.enterSetupToken]));
  expect(username()).toBeInvalid();
  expect(password()).toBeInvalid();
  expect(token()).toBeInvalid();
  expect(username()).toHaveFocus();
  // Typed in again, a field's error goes; a short password gets the rule.
  await user.type(username(), 'alex');
  expect(username()).toBeValid();
  await user.type(password(), 'abc');
  await user.type(token(), 'test-setup-token-0001');
  await user.click(screen.getByRole('button', { name: text.createAccount }));
  expect(await screen.findByRole('alert')).toHaveTextContent(text.badPassword);
  expect(password()).toHaveFocus();
  expect(api.setup).not.toHaveBeenCalled();
});

test("the new account's checks are the server's (R24)", () => {
  const ok = 'secret1';
  const token = 't';
  expect(checkNewAccount('', ok, token)).toEqual({ username: text.enterUsername });
  expect(checkNewAccount('..', ok, token)).toEqual({ username: text.badUsername });
  expect(checkNewAccount('a b', ok, token)).toEqual({ username: text.badUsername });
  expect(checkNewAccount('x'.repeat(33), ok, token)).toEqual({ username: text.badUsername });
  // Lowercased first, as the server does.
  expect(checkNewAccount('Alex.B-2_', ok, token)).toEqual({});
  expect(checkNewAccount('alex', '', token)).toEqual({ password: text.enterPassword });
  expect(checkNewAccount('alex', 'x'.repeat(129), token)).toEqual({ password: text.badPassword });
  expect(checkNewAccount('alex', 'ü'.repeat(6), token)).toEqual({});
  expect(checkNewAccount('alex', ok, '  ')).toEqual({ token: text.enterSetupToken });
});

test('a first account made meanwhile leads to the login', async () => {
  const api = fakeApi({ setup: () => Promise.reject(new ApiError(409, 'already_set_up', 'no')) });
  const { user, onAlreadySetUp } = open('setup', api);
  await createAccount(user);
  expect(onAlreadySetUp).toHaveBeenCalled();
});
