/** HOME ASSISTANT's login over the env login: LOGIN, SWITCH USER, the web login in its place, LOG OUT back to it. */
import { screen, within } from '@testing-library/react';

import { ApiError } from '../../../api/client';
import type { HaStatusReply } from '../../../api/types';
import { fakeHa, openHa, section, status, words } from './renderHa.test-helper';

const field = (name: string) => within(section()).getByLabelText(name);
const button = (name: string) => within(section()).getByRole('button', { name });
const form = () => screen.queryByRole('form', { name: words.loginForm });

const ENV = status({ from_env: true, username: 'server', env_username: 'server' });
const WEB_OVER_ENV = status({ env_login: true, username: 'anna', env_username: 'server' });
/** The LOGIN readout's value. */
const login = (value: string) => within(section()).getByText(value);

/** A server whose status is `reply()` at each read. */
function server(first: HaStatusReply) {
  let reply = first;
  const ha = fakeHa({ status: vi.fn(() => Promise.resolve(reply)) });
  return { ha, set: (next: HaStatusReply) => (reply = next) };
}

test('the env login says so, has no LOG OUT, and offers SWITCH USER', async () => {
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(ENV) }) });
  expect(within(section()).getByText(words.login)).toBeInTheDocument();
  expect(login(words.logins.env)).toBeInTheDocument();
  expect(within(section()).getByText('server')).toBeInTheDocument();
  expect(within(section()).queryByRole('button', { name: words.logOut })).toBeNull();
  expect(button(words.switchUser)).toBeEnabled();
  expect(form()).toBeNull();
});

test('SWITCH USER opens the form under it, its URL filled in and what it does said; CANCEL closes it', async () => {
  const { user } = await openHa({ ha: fakeHa({ status: () => Promise.resolve(ENV) }) });
  await user.click(button(words.switchUser));
  expect(form()).toBeInTheDocument();
  expect(field(words.url)).toHaveValue('http://192.168.1.20:8123');
  expect(field(words.username)).toHaveFocus();
  expect(within(section()).getByText(words.switchHint)).toBeInTheDocument();
  // The env login stays shown above it.
  expect(login(words.logins.env)).toBeInTheDocument();
  expect(within(section()).queryByRole('button', { name: words.switchUser })).toBeNull();
  await user.type(field(words.password), 'typed');
  await user.click(button(words.cancel));
  expect(form()).toBeNull();
  await user.click(button(words.switchUser));
  expect(field(words.password)).toHaveValue('');
});

test('a login there takes the env login’s place: the page says so, and LOG OUT goes back to it', async () => {
  const { ha, set } = server(ENV);
  ha.login = vi.fn(() => {
    set(WEB_OVER_ENV);
    return Promise.resolve({ result: 'logged_in' as const });
  });
  ha.logout = vi.fn(() => {
    set(ENV);
    return Promise.resolve();
  });
  const { user } = await openHa({ ha });
  await user.click(button(words.switchUser));
  await user.type(field(words.username), 'anna');
  await user.type(field(words.password), 'secret pw');
  await user.click(button(words.logIn));
  expect(ha.login).toHaveBeenCalledWith('http://192.168.1.20:8123', 'anna', 'secret pw');
  expect(form()).toBeNull();
  expect(login(words.logins.web)).toBeInTheDocument();
  expect(within(section()).queryByText(words.logins.env)).toBeNull();

  await user.click(button(words.logOut));
  const dialog = screen.getByRole('alertdialog', { name: words.logOutToEnvTitle });
  expect(dialog).toHaveAccessibleDescription(words.logOutToEnvBody('server'));
  await user.click(within(dialog).getByRole('button', { name: words.logOut }));
  expect(ha.logout).toHaveBeenCalledOnce();
  expect(login(words.logins.env)).toBeInTheDocument();
  expect(within(section()).getByText('server')).toBeInTheDocument();
  expect(form()).toBeNull();
});

test('LOG OUT over a refused server settings login says the server stays logged out', async () => {
  const reply = status({ env_login: true, env_username: 'server', env_login_blocked: true });
  const { user } = await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
  expect(login(words.logins.web)).toBeInTheDocument();
  await user.click(button(words.logOut));
  const dialog = screen.getByRole('alertdialog', { name: words.logOutTitle });
  expect(dialog).toHaveAccessibleDescription(words.logOutBlockedBody);
});

test('a refused login there keeps the form open with its line', async () => {
  const ha = fakeHa({
    status: () => Promise.resolve(ENV),
    login: vi.fn(() => Promise.reject(new ApiError(401, 'wrong_login', ''))),
  });
  const { user } = await openHa({ ha });
  await user.click(button(words.switchUser));
  await user.type(field(words.username), 'anna');
  await user.type(field(words.password), 'wrong');
  await user.click(button(words.logIn));
  expect(within(section()).getByRole('alert')).toHaveTextContent(words.wrongLogin);
  expect(form()).toBeInTheDocument();
});

test('the env login refused for good: the form is open at once, no SWITCH USER and no CANCEL', async () => {
  const reply = status({ status: 'logged_out', from_env: true, env_error: 'wrong_login' });
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
  expect(form()).toBeInTheDocument();
  expect(field(words.url)).toHaveValue('http://192.168.1.20:8123');
  expect(within(section()).getByText(words.envFixLogin)).toBeInTheDocument();
  expect(within(section()).queryByRole('button', { name: words.switchUser })).toBeNull();
  expect(within(section()).queryByRole('button', { name: words.cancel })).toBeNull();
  expect(within(section()).queryByText(words.switchHint)).toBeNull();
});

test('the env login unreachable: TRY AGAIN, and the form only behind SWITCH USER', async () => {
  const reply = status({ status: 'logged_out', from_env: true, env_error: 'ha_unreachable' });
  await openHa({ ha: fakeHa({ status: () => Promise.resolve(reply) }) });
  expect(form()).toBeNull();
  expect(button(words.retryLabel)).toBeEnabled();
  expect(button(words.switchUser)).toBeEnabled();
});

test('a two-factor code over the env login: the code step, then the web login', async () => {
  const { ha, set } = server(status({ status: 'logged_out', from_env: true, env_error: 'two_factor' }));
  ha.login = vi.fn(() => Promise.resolve({ result: 'two_factor' as const }));
  ha.sendCode = vi.fn(() => {
    set(WEB_OVER_ENV);
    return Promise.resolve({ result: 'logged_in' as const });
  });
  const { user } = await openHa({ ha });
  expect(within(section()).getByText(words.envFixTwoFactor)).toBeInTheDocument();
  await user.type(field(words.username), 'anna');
  await user.type(field(words.password), 'secret pw');
  await user.click(button(words.logIn));
  await user.type(screen.getByLabelText(words.code), '246810');
  await user.click(button(words.verify));
  expect(ha.sendCode).toHaveBeenCalledWith('246810');
  expect(login(words.logins.web)).toBeInTheDocument();
});

test('a web login without an env login has no LOGIN, and LOG OUT says music stops', async () => {
  const { user } = await openHa();
  expect(within(section()).queryByText(words.login)).toBeNull();
  await user.click(button(words.logOut));
  expect(screen.getByRole('alertdialog', { name: words.logOutTitle })).toHaveAccessibleDescription(words.logOutBody);
});
