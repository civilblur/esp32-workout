import { act, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { ApiError, type ApiClient } from '../../../api/client';
import type { McpTokenRow, NewMcpToken } from '../../../api/types';
import { copy } from '../../copy';
import { MAX_MCP_TOKENS } from './McpTokensSection';
import { openSettings } from './renderSettings.test-helper';

const words = copy.mcpTokens;
const TOKEN = `sibyl_mcp_${'3f'.repeat(32)}`;
const NOW = new Date(2026, 11, 29, 12, 0).getTime();

const button = (name: string) => screen.getByRole('button', { name });
const card = () => screen.getByRole('region', { name: words.title });
const rows = () => within(card()).queryAllByRole('listitem').map((row) => row.textContent);

const row = (id: number, name: string, over: Partial<McpTokenRow> = {}): McpTokenRow => ({
  id,
  name,
  created_by: 'alex',
  created_at_ms: new Date(2026, 11, 12, 9, 0).getTime(),
  last_used_ms: null,
  ...over,
});

/** A server holding `tokens`: making one adds it, removing one takes it away. */
function server(tokens: McpTokenRow[]): Partial<ApiClient> {
  return {
    mcpTokens: () => Promise.resolve(tokens.map((t) => ({ ...t }))),
    createMcpToken: (name: string) => {
      const id = tokens.length + 1;
      tokens.push(row(id, name, { created_at_ms: NOW }));
      return Promise.resolve<NewMcpToken>({ id, name, token: TOKEN, created_at_ms: NOW });
    },
    removeMcpToken: (id: number) => {
      tokens.splice(
        tokens.findIndex((t) => t.id === id),
        1,
      );
      return Promise.resolve();
    },
  };
}

async function open(overrides: Partial<ApiClient> = {}, width = 1280) {
  const page = await openSettings(overrides, { width, now: () => NOW });
  return { ...page, user: userEvent.setup() };
}

test.each([1280, 390])('lists the tokens: who made them, when last used (%i px)', async (width) => {
  await open(
    server([
      row(1, 'Claude Code', { last_used_ms: new Date(2026, 11, 29, 10, 42).getTime() }),
      row(2, 'Laptop assistant', { created_by: 'sam', last_used_ms: new Date(2026, 11, 28, 8, 0).getTime() }),
      row(3, 'Spare'),
    ]),
    width,
  );
  expect(rows()).toEqual([
    `Claude Code${words.made('12 Dec', words.you)}${words.lastUsed('10:42')}${words.remove}`,
    `Laptop assistant${words.made('12 Dec', 'sam')}${words.lastUsed('28 Dec')}${words.remove}`,
    `Spare${words.made('12 Dec', words.you)}${words.neverUsed}${words.remove}`,
  ]);
});

test('no tokens says so', async () => {
  await open();
  expect(within(card()).getByText(words.none)).toBeInTheDocument();
});

test('a list that never came offers to retry', async () => {
  let fail = true;
  await open({ mcpTokens: () => (fail ? Promise.reject(new ApiError(0, 'offline', '')) : Promise.resolve([])) });
  expect(within(card()).getByText(copy.load.failed)).toBeInTheDocument();
  fail = false;
  await userEvent.setup().click(within(card()).getByRole('button', { name: copy.banner.retry }));
  expect(within(card()).getByText(words.none)).toBeInTheDocument();
});

test('NEW TOKEN shows the token once, COPY puts it on the clipboard, and closing drops it', async () => {
  const { user, api } = await open(server([]));
  const writeText = vi.fn(() => Promise.resolve());
  Object.defineProperty(navigator, 'clipboard', { value: { writeText }, configurable: true });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), '  Claude Code ');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  expect(api.createMcpToken).toHaveBeenCalledWith('Claude Code');
  expect(within(layer).getByText(TOKEN)).toBeInTheDocument();
  expect(within(layer).getByText(words.shownOnce)).toBeInTheDocument();
  // The list behind has it at once.
  expect(rows()).toEqual([`Claude Code${words.made('29 Dec', words.you)}${words.neverUsed}${words.remove}`]);
  const command = `claude mcp add --transport http workout ${window.location.origin}/mcp --header "Authorization: Bearer ${TOKEN}"`;
  expect(within(layer).getByText(command)).toBeInTheDocument();
  expect(within(layer).getByText(words.commandHolds)).toBeInTheDocument();

  await user.click(within(layer).getByRole('button', { name: words.copyToken }));
  expect(writeText).toHaveBeenLastCalledWith(TOKEN);
  expect(within(layer).getByRole('button', { name: words.copied })).toBeInTheDocument();
  await user.click(within(layer).getByRole('button', { name: words.copyCommand }));
  expect(writeText).toHaveBeenLastCalledWith(command);
  await user.click(within(layer).getByRole('button', { name: words.copyAddress }));
  expect(writeText).toHaveBeenLastCalledWith(`${window.location.origin}/mcp`);

  await user.click(within(layer).getByRole('button', { name: words.done }));
  await act(async () => {});
  expect(screen.queryByRole('dialog', { name: words.newToken })).not.toBeInTheDocument();
  expect(screen.queryByText(TOKEN, { exact: false })).not.toBeInTheDocument();
  expect(rows()).toEqual([`Claude Code${words.made('29 Dec', words.you)}${words.neverUsed}${words.remove}`]);
});

test('COPIED goes back to its label after a moment', async () => {
  const { user } = await open(server([]));
  Object.defineProperty(navigator, 'clipboard', { value: { writeText: () => Promise.resolve() }, configurable: true });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), 'Claude Code');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  vi.useFakeTimers({ shouldAdvanceTime: true });
  try {
    await user.click(within(layer).getByRole('button', { name: words.copyCommand }));
    expect(within(layer).getByRole('button', { name: words.copied })).toBeInTheDocument();
    await act(async () => {
      await vi.advanceTimersByTimeAsync(2100);
    });
    expect(within(layer).getByRole('button', { name: words.copyCommand })).toBeInTheDocument();
    expect(within(layer).queryByRole('button', { name: words.copied })).not.toBeInTheDocument();
  } finally {
    vi.useRealTimers();
  }
});

test('without a clipboard (plain HTTP) COPY selects the text to copy by hand', async () => {
  const { user } = await open(server([]));
  Object.defineProperty(navigator, 'clipboard', { value: undefined, configurable: true });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), 'Claude Code');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  // Known before the tap: the buttons say they select.
  expect(within(layer).queryByRole('button', { name: words.copyToken })).toBeNull();
  expect(within(layer).getByRole('button', { name: words.selectCommand })).toBeInTheDocument();
  expect(within(layer).getByRole('button', { name: words.selectAddress })).toBeInTheDocument();
  await user.click(within(layer).getByRole('button', { name: words.selectToken }));
  expect(within(layer).getByText(words.copyByHand)).toBeInTheDocument();
  expect(window.getSelection()?.toString()).toBe(TOKEN);
});

test('without a clipboard on a touch screen, the line says how to copy by touch, not Ctrl+C (walk F15)', async () => {
  const { user } = await open(server([]));
  Object.defineProperty(navigator, 'clipboard', { value: undefined, configurable: true });
  const media = window.matchMedia;
  const coarse = vi.spyOn(window, 'matchMedia').mockImplementation((query: string) =>
    query === '(pointer: coarse)' ? ({ ...media(query), matches: true } as MediaQueryList) : media(query),
  );
  try {
    await user.click(button(words.newToken));
    const layer = screen.getByRole('dialog', { name: words.newToken });
    await user.type(within(layer).getByLabelText(words.name), 'Claude Code');
    await user.click(within(layer).getByRole('button', { name: words.makeToken }));
    await user.click(within(layer).getByRole('button', { name: words.selectToken }));
    expect(within(layer).getByText(words.copyByHandTouch)).toBeInTheDocument();
    expect(within(layer).queryByText(words.copyByHand)).toBeNull();
  } finally {
    coarse.mockRestore();
  }
});

test('a refused name says why at the field', async () => {
  const { user } = await open({
    ...server([]),
    createMcpToken: () => Promise.reject(new ApiError(400, 'bad_name', 'name: 1 to 64 characters')),
  });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  const input = within(layer).getByLabelText(words.name);
  expect(input).toHaveAccessibleDescription(words.badName);
  expect(input).toHaveFocus();
});

test('a name in use says so at the field', async () => {
  const { user } = await open({
    ...server([row(1, 'Claude Code')]),
    createMcpToken: () => Promise.reject(new ApiError(409, 'name_taken', '')),
  });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), 'Claude Code');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  const input = within(layer).getByLabelText(words.name);
  expect(input).toHaveAccessibleDescription(words.nameTaken);
  expect(input).toHaveFocus();
});

test('once the token is shown, × asks first; DONE closes at once', async () => {
  const { user } = await open(server([]));
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), 'Claude Code');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  await user.click(within(layer).getByRole('button', { name: 'Close' }));
  const confirm = screen.getByRole('alertdialog', { name: words.closeTitle });
  expect(confirm).toHaveAccessibleDescription(words.closeBody);
  await user.click(within(confirm).getByRole('button', { name: 'CANCEL' }));
  expect(within(layer).getByText(TOKEN)).toBeInTheDocument();
  await user.click(within(layer).getByRole('button', { name: 'Close' }));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.close }));
  await act(async () => {});
  expect(screen.queryByRole('dialog', { name: words.newToken })).not.toBeInTheDocument();
});

test('the day a token was made has its year when it is not this year', async () => {
  await open(server([row(1, 'Old', { created_at_ms: new Date(2025, 10, 3, 9, 0).getTime() })]));
  expect(rows()).toEqual([`Old${words.made('3 Nov 2025', words.you)}${words.neverUsed}${words.remove}`]);
});

test('too many tokens says so, reads the list again, and NEW TOKEN is off at the cap', async () => {
  const tokens = Array.from({ length: MAX_MCP_TOKENS - 1 }, (_, i) => row(i + 1, `Assistant ${i + 1}`));
  const { user, api } = await open({
    ...server(tokens),
    createMcpToken: () => {
      // Another browser made the twentieth meanwhile.
      tokens.push(row(MAX_MCP_TOKENS, 'Elsewhere'));
      return Promise.reject(new ApiError(409, 'too_many_tokens', ''));
    },
  });
  await user.click(button(words.newToken));
  const layer = screen.getByRole('dialog', { name: words.newToken });
  await user.type(within(layer).getByLabelText(words.name), 'One more');
  await user.click(within(layer).getByRole('button', { name: words.makeToken }));
  expect(within(layer).getByText(words.full)).toBeInTheDocument();
  expect(api.mcpTokens).toHaveBeenCalledTimes(2);
  await user.click(within(layer).getByRole('button', { name: 'Close' }));
  expect(rows()).toHaveLength(MAX_MCP_TOKENS);
  expect(within(card()).getByText(words.full)).toBeInTheDocument();
  expect(button(words.newToken)).toBeDisabled();
});

test('REMOVE asks first, then removes', async () => {
  const { user, api } = await open(server([row(1, 'Claude Code'), row(2, 'Spare')]));
  await user.click(button(words.removeToken('Claude Code')));
  const confirm = screen.getByRole('alertdialog', { name: words.removeTitle('Claude Code') });
  expect(confirm).toHaveAccessibleDescription(words.removeBody);
  await user.click(within(confirm).getByRole('button', { name: 'CANCEL' }));
  expect(api.removeMcpToken).not.toHaveBeenCalled();
  await user.click(button(words.removeToken('Claude Code')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(api.removeMcpToken).toHaveBeenCalledWith(1);
  expect(rows()).toEqual([`Spare${words.made('12 Dec', words.you)}${words.neverUsed}${words.remove}`]);
});

test('a password change reads the tokens again (the server removed them)', async () => {
  const tokens = [row(1, 'Claude Code')];
  const { user, api } = await open({
    ...server(tokens),
    changePassword: () => {
      tokens.length = 0;
      return Promise.resolve();
    },
  });
  expect(rows()).toHaveLength(1);
  await user.click(button(copy.settings.changePassword));
  const layer = screen.getByRole('dialog', { name: copy.settings.changePassword });
  expect(within(layer).getByText(copy.settings.passwordEnds)).toBeInTheDocument();
  await user.type(within(layer).getByLabelText(copy.settings.currentPassword), 'old-password');
  await user.type(within(layer).getByLabelText(copy.settings.newPassword), 'new-password-1');
  await user.click(within(layer).getByRole('button', { name: copy.settings.savePassword }));
  await act(async () => {});
  expect(api.mcpTokens).toHaveBeenCalledTimes(2);
  expect(within(card()).getByText(words.none)).toBeInTheDocument();
});
