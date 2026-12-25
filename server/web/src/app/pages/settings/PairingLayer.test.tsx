import { act, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { ApiError, type ApiClient } from '../../../api/client';
import type { DeviceRow } from '../../../api/types';
import { copy } from '../../copy';
import { deviceRow, openSettings } from './renderSettings.test-helper';

const words = copy.settings;
const NOW = new Date('2026-12-25T07:30:00+01:00').getTime();

/** A server with `devices` and a code that lives ten minutes from the time of asking. */
function server(devices: DeviceRow[] = []) {
  let issued = 0;
  const api = {
    devices: () => Promise.resolve([...devices]),
    issuePairingCode: () =>
      Promise.resolve({ code: issued++ === 0 ? '417902' : '055310', expires_at_ms: Date.now() + 600_000 }),
    revokeDevice: (id: number) => {
      devices.splice(
        devices.findIndex((d) => d.id === id),
        1,
      );
      return Promise.resolve();
    },
  } satisfies Partial<ApiClient>;
  return { api, devices };
}

// Only the intervals and the clock are faked, so user-event's own waits run.
beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setInterval', 'clearInterval', 'Date', 'performance'] });
  vi.setSystemTime(NOW);
});
afterEach(() => vi.useRealTimers());

const button = (name: string) => screen.getByRole('button', { name });
const card = () => screen.getByRole('region', { name: words.devices });
const layer = () => screen.getByRole('dialog', { name: words.pair });
const tick = (ms: number) => act(() => vi.advanceTimersByTimeAsync(ms));

async function pair(overrides: Partial<ApiClient>) {
  const page = await openSettings(overrides);
  const user = userEvent.setup();
  await user.click(button(words.pair));
  return { ...page, user };
}

test.each([1280, 390])('lists the devices with their state at %i px', async (width) => {
  const { api } = server([
    deviceRow(1, 'Workout display', { last_seen_ms: NOW }),
    deviceRow(2, 'Old display', { revoked: true }),
    deviceRow(3, 'Spare'),
  ]);
  await openSettings(api, { width });
  const rows = within(card()).getAllByRole('listitem');
  expect(rows.map((row) => row.textContent)).toEqual([
    `Workout displaySynced 07:30${words.remove}`,
    `SpareNever synced${words.remove}`,
  ]);
});

test('no device reads so', async () => {
  await openSettings(server().api);
  expect(within(card()).getByText(copy.frame.noDevice)).toBeInTheDocument();
});

test('devices that cannot be read say so, with RETRY', async () => {
  const devices = vi
    .fn<ApiClient['devices']>()
    .mockRejectedValueOnce(new ApiError(0, 'offline', ''))
    .mockResolvedValue([deviceRow(1, 'Workout display')]);
  await openSettings({ devices });
  expect(within(card()).getByRole('alert')).toHaveTextContent(copy.load.failed);
  expect(within(card()).queryByText(copy.frame.noDevice)).not.toBeInTheDocument();
  await userEvent.setup().click(button(copy.banner.retry));
  expect(within(card()).getByText('Workout display')).toBeInTheDocument();
});

test('pairing code is grouped and counts down', async () => {
  await pair(server().api);
  expect(within(layer()).getByText('417 902')).toBeInTheDocument();
  expect(within(layer()).getByText(words.typeOnDevice)).toBeInTheDocument();
  expect(within(layer()).getByText(words.expiresIn('10:00'))).toBeInTheDocument();
  await tick(19_000);
  expect(within(layer()).getByText(words.expiresIn('9:41'))).toBeInTheDocument();
});

// The server's clock against the browser's: ten minutes behind it, or ahead.
test.each([-600_000, 600_000])('a browser clock %i ms off still counts ten minutes', async (skew) => {
  const { api } = server();
  await pair({
    ...api,
    issuePairingCode: () => Promise.resolve({ code: '417902', expires_at_ms: NOW + skew + 600_000 }),
  });
  expect(within(layer()).getByText(words.expiresIn('10:00'))).toBeInTheDocument();
  await tick(19_000);
  expect(within(layer()).getByText(words.expiresIn('9:41'))).toBeInTheDocument();
  await tick(581_000);
  expect(within(layer()).getByText(words.expired)).toBeInTheDocument();
});

test('a clock set back while the code is shown changes nothing', async () => {
  await pair(server().api);
  vi.setSystemTime(NOW - 600_000);
  await tick(19_000);
  expect(within(layer()).getByText(words.expiresIn('9:41'))).toBeInTheDocument();
});

// `performance.now()` may stand still while the computer sleeps; the wall clock does not.
test('time asleep counts', async () => {
  await pair(server().api);
  vi.setSystemTime(NOW + 300_000);
  await tick(1000);
  expect(within(layer()).getByText(words.expiresIn('4:59'))).toBeInTheDocument();
  vi.setSystemTime(NOW + 600_000);
  await tick(1000);
  expect(within(layer()).getByText(words.expired)).toBeInTheDocument();
});

test('the countdown starts when the reply arrives', async () => {
  let answer = () => {};
  const { api } = server();
  await pair({
    ...api,
    issuePairingCode: () =>
      new Promise((resolve) => (answer = () => resolve({ code: '417902', expires_at_ms: NOW + 600_000 }))),
  });
  await tick(30_000);
  await act(async () => answer());
  expect(within(layer()).getByText(words.expiresIn('10:00'))).toBeInTheDocument();
});

test('an expired code offers a new one', async () => {
  const { api, user } = await pair(server().api);
  await tick(600_000);
  expect(within(layer()).getByText(words.expired)).toBeInTheDocument();
  expect(screen.queryByText('417 902')).not.toBeInTheDocument();
  await user.click(button(words.newCode));
  expect(within(layer()).getByText('055 310')).toBeInTheDocument();
  expect(within(layer()).getByText(words.expiresIn('10:00'))).toBeInTheDocument();
  expect(api.issuePairingCode).toHaveBeenCalledTimes(2);
});

test('a new device appears while pairing', async () => {
  const backend = server([deviceRow(1, 'Old display', { revoked: true })]);
  const { api } = await pair(backend.api);
  await tick(3000);
  expect(within(layer()).queryByRole('status')).toBeEmptyDOMElement();
  backend.devices.push(deviceRow(3, 'Workout display'));
  await tick(3000);
  expect(within(layer()).getByRole('status')).toHaveTextContent(words.paired('Workout display'));
  // The code is used up: it goes, and nothing more is asked.
  expect(screen.queryByText('417 902')).not.toBeInTheDocument();
  const reads = vi.mocked(api.devices).mock.calls.length;
  await tick(9000);
  expect(api.devices).toHaveBeenCalledTimes(reads);
  expect(within(card()).getByText('Workout display')).toBeInTheDocument();
});

test('closing forgets the code and stops asking; the next opening makes its own', async () => {
  const { api, user } = await pair(server().api);
  await user.click(button('Close'));
  expect(screen.queryByText('417 902')).not.toBeInTheDocument();
  const reads = vi.mocked(api.devices).mock.calls.length;
  await tick(9000);
  expect(api.devices).toHaveBeenCalledTimes(reads);
  await user.click(button(words.pair));
  expect(within(layer()).getByText('055 310')).toBeInTheDocument();
});

test('leaving the page stops asking', async () => {
  const { api, view } = await pair(server().api);
  view.unmount();
  const reads = vi.mocked(api.devices).mock.calls.length;
  await tick(9000);
  expect(api.devices).toHaveBeenCalledTimes(reads);
});

test('the code is stored nowhere', async () => {
  const set = vi.spyOn(Storage.prototype, 'setItem');
  await pair(server().api);
  expect(set).not.toHaveBeenCalled();
  expect(location.href).not.toContain('417');
  set.mockRestore();
});

test.each([
  [new ApiError(503, 'busy', ''), copy.login.busy],
  [new ApiError(429, 'rate_limited', ''), copy.login.rateLimited],
  [new ApiError(0, 'offline', ''), copy.banner.offline],
  [new ApiError(500, 'internal', ''), words.failed],
])('a code that cannot be made says why (%s) and can be asked again', async (error, text) => {
  const { api } = server();
  const issuePairingCode = vi.fn(api.issuePairingCode).mockRejectedValueOnce(error);
  const { user } = await pair({ ...api, issuePairingCode });
  expect(within(layer()).getByRole('alert')).toHaveTextContent(text);
  await user.click(button(words.newCode));
  expect(within(layer()).getByText('417 902')).toBeInTheDocument();
});

test('removing a device asks first', async () => {
  const { api } = server([deviceRow(1, 'Workout display')]);
  const page = await openSettings(api);
  const user = userEvent.setup();
  await user.click(button(words.removeDevice('Workout display')));
  const confirm = screen.getByRole('alertdialog', { name: words.removeDeviceTitle('Workout display') });
  expect(confirm).toHaveAccessibleDescription(words.removeDeviceBody);
  await user.click(within(confirm).getByRole('button', { name: 'CANCEL' }));
  expect(page.api.revokeDevice).not.toHaveBeenCalled();
  await user.click(button(words.removeDevice('Workout display')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(page.api.revokeDevice).toHaveBeenCalledWith(1);
  expect(screen.queryByRole('alertdialog')).not.toBeInTheDocument();
  expect(within(card()).getByText(copy.frame.noDevice)).toBeInTheDocument();
});

test('a removal that fails says so and keeps the device', async () => {
  const { api } = server([deviceRow(1, 'Workout display')]);
  await openSettings({ ...api, revokeDevice: () => Promise.reject(new ApiError(0, 'offline', '')) });
  const user = userEvent.setup();
  await user.click(button(words.removeDevice('Workout display')));
  await user.click(within(screen.getByRole('alertdialog')).getByRole('button', { name: words.remove }));
  expect(screen.queryByRole('alertdialog')).not.toBeInTheDocument();
  expect(within(card()).getByRole('alert')).toHaveTextContent(copy.banner.offline);
  expect(within(card()).getByText('Workout display')).toBeInTheDocument();
});
