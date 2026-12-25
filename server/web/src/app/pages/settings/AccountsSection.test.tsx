import { act, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { ApiError, createApiClient, type ApiClient } from '../../../api/client';
import { copy } from '../../copy';
import { openSettings } from './renderSettings.test-helper';

const words = copy.settings;

const button = (name: string) => screen.getByRole('button', { name });
const card = () => screen.getByRole('region', { name: words.accounts });
const dialog = (name: string) => screen.getByRole('dialog', { name });
const field = (label: string) => screen.getByLabelText(label);
const rows = () => within(card()).getAllByRole('listitem').map((row) => row.textContent);

async function open(overrides: Partial<ApiClient> = {}, width = 1280) {
  const page = await openSettings(overrides, { width });
  return { ...page, user: userEvent.setup() };
}

test.each([1280, 390])('remove account asks first; yourself has no remove (%i px)', async (width) => {
  const names = ['alex', 'sam'];
  const { user, api } = await open(
    {
      accounts: () => Promise.resolve([...names]),
      removeAccount: () => {
        names.pop();
        return Promise.resolve();
      },
    },
    width,
  );
  expect(rows()).toEqual([`alex ${words.you}${words.changePassword}`, `sam${words.remove}`]);
  expect(screen.queryByRole('button', { name: words.removeUser('alex') })).not.toBeInTheDocument();
  await user.click(button(words.removeUser('sam')));
  const confirm = screen.getByRole('alertdialog', { name: words.removeUserTitle('sam') });
  expect(confirm).toHaveAccessibleDescription(words.removeUserBody);
  await user.click(within(confirm).getByRole('button', { name: 'CANCEL' }));
  expect(api.removeAccount).not.toHaveBeenCalled();
  await user.click(button(words.removeUser('sam')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(api.removeAccount).toHaveBeenCalledWith('sam');
  expect(rows()).toHaveLength(1);
});

test('an account already removed elsewhere just goes', async () => {
  const names = ['alex', 'sam'];
  const { user } = await open({
    accounts: () => Promise.resolve([...names]),
    removeAccount: () => {
      names.pop();
      return Promise.reject(new ApiError(404, 'not_found', ''));
    },
  });
  await user.click(button(words.removeUser('sam')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(rows()).toHaveLength(1);
  expect(within(card()).queryByRole('alert')).not.toBeInTheDocument();
});

test('a removal answered not_found that leaves the name says it failed', async () => {
  const { user } = await open({ removeAccount: () => Promise.reject(new ApiError(404, 'not_found', '')) });
  await user.click(button(words.removeUser('sam')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(within(card()).getByRole('alert')).toHaveTextContent(words.failed);
  expect(rows()).toHaveLength(2);
});

test('a removal answered not_found with no list to check says it failed', async () => {
  const accounts = vi
    .fn<ApiClient['accounts']>()
    .mockResolvedValueOnce(['alex', 'sam'])
    .mockRejectedValue(new ApiError(0, 'offline', ''));
  const { user } = await open({ accounts, removeAccount: () => Promise.reject(new ApiError(404, 'not_found', '')) });
  await user.click(button(words.removeUser('sam')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(within(card()).getByRole('alert')).toHaveTextContent(words.failed);
});

test('a wrong current password does not end this session', async () => {
  const onUnauthorized = vi.fn();
  const client = createApiClient({
    fetch: () => Promise.resolve(new Response('{"error":"bad_login","detail":""}', { status: 401 })),
    onUnauthorized,
  });
  const { user } = await open({ changePassword: client.changePassword });
  await changePassword(user);
  expect(field(words.currentPassword)).toHaveAccessibleDescription(words.wrongPassword);
  expect(onUnauthorized).not.toHaveBeenCalled();
});

test('accounts that cannot be read say so, with RETRY', async () => {
  const accounts = vi
    .fn<ApiClient['accounts']>()
    .mockRejectedValueOnce(new ApiError(0, 'offline', ''))
    .mockResolvedValue(['alex']);
  const { user } = await open({ accounts });
  expect(within(card()).getByRole('alert')).toHaveTextContent(copy.load.failed);
  await user.click(button(copy.banner.retry));
  expect(rows()).toHaveLength(1);
});

async function changePassword(user: ReturnType<typeof userEvent.setup>) {
  await user.click(button(words.changePassword));
  await user.type(field(words.currentPassword), 'secret1');
  await user.type(field(words.newPassword), 'secret2');
  await user.click(button(words.savePassword));
}

test('change password shows a wrong password', async () => {
  const { user, api } = await open({ changePassword: () => Promise.reject(new ApiError(401, 'bad_login', '')) });
  await user.click(button(words.changePassword));
  expect(field(words.currentPassword)).toHaveAttribute('type', 'password');
  expect(field(words.currentPassword)).toHaveAttribute('autocomplete', 'current-password');
  expect(field(words.newPassword)).toHaveAttribute('type', 'password');
  expect(field(words.newPassword)).toHaveAttribute('autocomplete', 'new-password');
  await user.type(field(words.currentPassword), 'secret1');
  await user.type(field(words.newPassword), 'secret2{Enter}');
  expect(api.changePassword).toHaveBeenCalledWith({ current_password: 'secret1', new_password: 'secret2' });
  expect(field(words.currentPassword)).toHaveAccessibleDescription(words.wrongPassword);
  expect(field(words.currentPassword)).toHaveFocus();
  expect(field(words.currentPassword)).toHaveValue('');
  expect(field(words.newPassword)).toHaveValue('');
});

test('a changed password says the other browsers are logged out', async () => {
  const set = vi.spyOn(Storage.prototype, 'setItem');
  const { user } = await open({ changePassword: () => Promise.resolve() });
  await changePassword(user);
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  expect(within(card()).getByText(words.passwordChanged)).toBeInTheDocument();
  await user.click(button(words.changePassword));
  expect(field(words.currentPassword)).toHaveValue('');
  expect(field(words.newPassword)).toHaveValue('');
  expect(screen.queryByText(words.passwordChanged)).not.toBeInTheDocument();
  expect(set).not.toHaveBeenCalled();
  set.mockRestore();
});

test.each([
  [new ApiError(422, 'bad_password', ''), copy.login.badPassword],
  [new ApiError(503, 'busy', ''), copy.login.busy],
  [new ApiError(429, 'rate_limited', ''), copy.login.rateLimited],
  [new ApiError(0, 'offline', ''), copy.banner.offline],
  [new ApiError(500, 'internal', ''), words.failed],
])('a refused password change says why (%s)', async (error, text) => {
  const { user } = await open({ changePassword: () => Promise.reject(error) });
  await changePassword(user);
  expect(within(dialog(words.changePassword)).getByRole('alert')).toHaveTextContent(text);
  expect(field(words.currentPassword)).toHaveValue('');
  expect(field(words.newPassword)).toHaveValue('');
});

test('a change under way is sent once and cannot be closed away', async () => {
  let answer = () => {};
  const { user, api } = await open({ changePassword: () => new Promise<void>((resolve) => (answer = resolve)) });
  await changePassword(user);
  await user.click(button(words.savePassword));
  await user.click(button('Close'));
  expect(dialog(words.changePassword)).toBeInTheDocument();
  expect(api.changePassword).toHaveBeenCalledTimes(1);
  await act(async () => answer());
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
});

async function addUser(user: ReturnType<typeof userEvent.setup>, name: string) {
  await user.click(button(words.addUser));
  await user.type(field(copy.login.username), name);
  await user.type(field(copy.login.password), 'secret1');
  await user.click(button(words.createUser));
}

test('adding a user lists it', async () => {
  const names = ['alex'];
  const { user, api } = await open({
    accounts: () => Promise.resolve([...names]),
    createAccount: ({ username }) => {
      names.push(username);
      return Promise.resolve();
    },
  });
  await addUser(user, 'kim');
  expect(api.createAccount).toHaveBeenCalledWith({ username: 'kim', password: 'secret1' });
  expect(screen.queryByRole('dialog')).not.toBeInTheDocument();
  expect(rows()).toHaveLength(2);
});

test('adding a taken user name says so', async () => {
  const { user } = await open({ createAccount: () => Promise.reject(new ApiError(409, 'username_taken', '')) });
  await addUser(user, 'sam');
  expect(field(copy.login.username)).toHaveAccessibleDescription(words.usernameTaken);
  expect(field(copy.login.username)).toHaveFocus();
  expect(field(copy.login.username)).toHaveValue('sam');
  expect(field(copy.login.password)).toHaveValue('');
  expect(field(copy.login.password)).toHaveAttribute('autocomplete', 'new-password');
});

test.each([
  [new ApiError(422, 'bad_username', ''), copy.login.badUsername],
  [new ApiError(422, 'bad_password', ''), copy.login.badPassword],
  [new ApiError(503, 'busy', ''), copy.login.busy],
])('a refused new user says why (%s)', async (error, text) => {
  const { user } = await open({ createAccount: () => Promise.reject(error) });
  await addUser(user, 'kim');
  expect(within(dialog(words.addUserTitle)).getByRole('alert')).toHaveTextContent(text);
  expect(field(copy.login.password)).toHaveValue('');
});
