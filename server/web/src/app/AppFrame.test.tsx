import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../test/fakeApi';
import { setTestWidth } from '../../test/setup';
import { seedRecords } from '../../test/snapshot';
import { ApiError, type ApiClient } from '../api/client';
import type { DeviceRow } from '../api/types';
import { SbProvider } from '../ds';
import { Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
import { AppFrame } from './AppFrame';
import { AppServicesProvider } from './context';
import { copy } from './copy';
import { navigate } from './router';
import { deviceStatusText } from './useDeviceStatus';

const NOW = new Date(2026, 11, 24, 12, 0).getTime();
const at = (day: number, hour: number, minute: number) => new Date(2026, 11, day, hour, minute).getTime();

function device(id: number, lastSeen: number | null, name = 'Workout display', revoked = false): DeviceRow {
  return { id, name, created_at_ms: 0, last_seen_ms: lastSeen, revoked };
}

async function open(path: string, width = 1280, overrides: Partial<ApiClient> = {}) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const api = fakeApi({ devices: () => Promise.resolve([device(1, at(24, 7, 30))]), ...overrides });
  const replica = new Replica(api);
  await replica.load().catch(() => {});
  const logOut = vi.fn();
  render(
    <SbProvider>
      <AppServicesProvider api={api} now={() => NOW}>
        <ReplicaProvider replica={replica}>
          <AppFrame username="alex" onLogOut={logOut} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  return { user: userEvent.setup(), api, replica, logOut };
}

const nav = () => screen.getByRole('navigation', { name: copy.nav.main });
const links = () => within(nav()).getAllByRole('link');
const currentLink = () => within(nav()).getByRole('link', { current: 'page' });
const title = () => screen.getByRole('heading', { level: 1 }).textContent;

afterEach(() => history.replaceState(null, '', '/'));

test('device status words', () => {
  const words = (devices: DeviceRow[]) => deviceStatusText(devices, NOW).text;
  expect(words([device(1, at(24, 7, 30))])).toBe('Synced 07:30');
  expect(words([device(1, at(23, 23, 59))])).toBe('Synced 23 Dec');
  expect(words([device(1, null)])).toBe('Never synced');
  expect(words([])).toBe('No device paired');
  expect(words([device(1, at(24, 7, 30), 'Old', true)])).toBe('No device paired');
  expect(deviceStatusText([], NOW).name).toBeNull();
  const newest = deviceStatusText(
    [device(1, null, 'Never'), device(2, at(23, 8, 0), 'Older'), device(3, at(24, 7, 30), 'Newest'), device(4, at(24, 9, 0), 'Gone', true)],
    NOW,
  );
  expect(newest).toEqual({ name: 'Newest', text: 'Synced 07:30' });
});

test('the frame marks the current page', async () => {
  await open('/stats');
  expect(links().map((link) => link.textContent)).toEqual([
    copy.nav.dashboard,
    copy.nav.stats,
    copy.nav.routines,
    copy.nav.exercises,
    copy.nav.equipment,
    copy.nav.settings,
  ]);
  expect(currentLink()).toHaveTextContent(copy.nav.stats);
  expect(title()).toBe(copy.nav.stats);
  expect(screen.getByText(copy.frame.device)).toBeInTheDocument();
  expect(screen.getByText('Workout display')).toBeInTheDocument();
  expect(screen.getByText('Synced 07:30')).toBeInTheDocument();
  expect(screen.getByText('alex')).toBeInTheDocument();
  expect(screen.getByRole('button', { name: copy.frame.logOut })).toBeInTheDocument();
  expect(await screen.findByText('V0.1.0')).toBeInTheDocument();
});

test.each([
  ['/', copy.nav.dashboard],
  ['/routines', copy.nav.routines],
  ['/routines/new', copy.nav.routines],
  ['/exercises/abc', copy.nav.exercises],
  ['/equipment', copy.nav.equipment],
  ['/settings', copy.nav.settings],
])('%s is under %s', async (path, label) => {
  await open(path);
  expect(currentLink()).toHaveTextContent(label);
});

test('a page that is not there', async () => {
  await open('/nope');
  expect(title()).toBe(copy.notFound);
  expect(within(nav()).queryByRole('link', { current: 'page' })).not.toBeInTheDocument();
});

test('a menu click routes in the app and puts the page back at the top', async () => {
  const { user } = await open('/');
  const scroller = screen.getByRole('main').firstElementChild as HTMLElement;
  let top = 300;
  Object.defineProperty(scroller, 'scrollTop', { get: () => top, set: (value: number) => (top = value) });
  await user.click(within(nav()).getByRole('link', { name: copy.nav.routines }));
  expect(location.pathname).toBe('/routines');
  expect(title()).toBe(copy.nav.routines);
  expect(top).toBe(0);

  // Another view of the same page stays where it is.
  act(() => navigate('/stats'));
  top = 200;
  act(() => navigate('/stats?range=1y'));
  expect(top).toBe(200);
  // The stats page's reads land.
  await act(async () => {});
});

test('phone tabs: five of them, and MORE holds equipment and settings', async () => {
  await open('/equipment', 390);
  expect(links().map((link) => link.textContent)).toEqual([
    copy.nav.home,
    copy.nav.stats,
    copy.nav.routines,
    copy.nav.exercises,
    copy.nav.more,
  ]);
  expect(currentLink()).toHaveTextContent(copy.nav.more);
  expect(screen.queryByRole('button', { name: copy.frame.logOut })).not.toBeInTheDocument();
});

test('MORE: the device, the two pages, LOG OUT and the version', async () => {
  const { user, logOut } = await open('/more', 390);
  expect(title()).toBe(copy.nav.more);
  const main = screen.getByRole('main');
  expect(within(main).getByText('Workout display')).toBeInTheDocument();
  expect(within(main).getByText('Synced 07:30')).toBeInTheDocument();
  expect(within(main).getByText('V0.1.0')).toBeInTheDocument();
  expect(within(main).getByRole('link', { name: copy.nav.equipment })).toHaveAttribute('href', '/equipment');
  await user.click(within(main).getByRole('button', { name: copy.frame.logOut }));
  expect(logOut).toHaveBeenCalled();
  await user.click(within(main).getByRole('link', { name: copy.nav.settings }));
  expect(location.pathname).toBe('/settings');
  expect(title()).toBe(copy.nav.settings);
});

test('a wide page has no MORE: it goes to the dashboard', async () => {
  await open('/more');
  expect(location.pathname).toBe('/');
  expect(title()).toBe(copy.nav.dashboard);
});

test('the device status is read again with each refresh of the records', async () => {
  const devices = vi
    .fn<ApiClient['devices']>()
    .mockResolvedValueOnce([device(1, null)])
    .mockResolvedValue([device(1, at(24, 11, 0))]);
  const { replica } = await open('/', 1280, { devices });
  expect(screen.getByText('Never synced')).toBeInTheDocument();
  await act(() => replica.refresh());
  expect(screen.getByText('Synced 11:00')).toBeInTheDocument();
});

test.each([
  ['offline', new ApiError(0, 'offline', 'no')],
  ['500', new ApiError(500, 'internal', 'no')],
  ['503', new ApiError(503, 'busy', 'no')],
])('a first load that fails (%s): no page, one notice, and RETRY loads', async (_, error) => {
  const loaded = { records: [], next: 0, more: false, db_id: 'd' };
  const changes = vi.fn<ApiClient['changes']>().mockRejectedValueOnce(error).mockResolvedValue(loaded);
  const { user } = await open('/', 1280, { changes });
  expect(title()).toBe(copy.nav.dashboard);
  expect(screen.getAllByRole('alert')).toHaveLength(1);
  expect(screen.getByRole('alert')).toHaveTextContent(copy.load.failed);
  expect(screen.queryByText(copy.dashboard.noSession)).not.toBeInTheDocument();
  expect(screen.queryByText(copy.dashboard.noRoutine)).not.toBeInTheDocument();
  await user.click(screen.getByRole('button', { name: copy.banner.retry }));
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
  expect(screen.getByText(copy.dashboard.noSession)).toBeInTheDocument();
});

test.each(['/stats', '/routines', '/exercises', '/equipment', '/settings'])(
  '%s has the failed load too',
  async (path) => {
    await open(path, 1280, { changes: () => Promise.reject(new ApiError(500, 'internal', 'no')) });
    expect(screen.getByRole('alert')).toHaveTextContent(copy.load.failed);
  },
);

test('a phone keeps its way back when the load failed', async () => {
  await open('/settings', 390, { changes: () => Promise.reject(new ApiError(500, 'internal', 'no')) });
  expect(within(screen.getByRole('main')).getByRole('link', { name: copy.nav.more })).toHaveAttribute('href', '/more');
});

test('MORE still works without the records', async () => {
  await open('/more', 390, { changes: () => Promise.reject(new ApiError(500, 'internal', 'no')) });
  expect(screen.getByRole('button', { name: copy.frame.logOut })).toBeInTheDocument();
  expect(screen.queryByText(copy.load.failed)).not.toBeInTheDocument();
});

test.each([
  ['offline', new ApiError(0, 'offline', 'no')],
  ['500', new ApiError(500, 'internal', 'no')],
])('a later failed pull (%s) keeps the page and shows the banner, and RETRY asks again', async (_, error) => {
  const loaded = { records: [], next: 0, more: false, db_id: 'd' };
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce(loaded)
    .mockRejectedValueOnce(error)
    .mockResolvedValue(loaded);
  const { user, replica } = await open('/', 1280, { changes });
  await act(() => replica.refresh().catch(() => {}));
  expect(screen.getByText(copy.dashboard.noSession)).toBeInTheDocument();
  expect(screen.getByRole('alert')).toHaveTextContent(copy.banner.offline);
  await user.click(screen.getByRole('button', { name: copy.banner.retry }));
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
});

test('below 900 px the session page takes the height the banner leaves: the banner is its own row under it', async () => {
  const loaded = { records: seedRecords, next: 9999, more: false, db_id: 'd' };
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce(loaded)
    .mockRejectedValue(new ApiError(0, 'offline', 'no'));
  const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine B')!;
  const { replica } = await open(`/session?routine=${routine.id}&variant=1`, 390, { changes });
  await act(() => replica.refresh().catch(() => {}));
  const page = document.querySelector('[data-component="SbPage"]')!;
  expect(page).toHaveAttribute('data-height', 'full');
  const banner = screen.getByRole('alert').closest('.sticky')!;
  // One column at least the scroller's height: the page, then the banner.
  expect(page.parentElement).toBe(banner.parentElement);
  expect(page.parentElement).toHaveClass('flex', 'min-h-full', 'flex-col');
  expect(page.nextElementSibling).toBe(banner);
  expect(banner).toHaveClass('flex-none');
  expect(page.parentElement!.parentElement).toHaveAttribute('data-component', 'SbScroll');
});

test('a save that does not reach the server shows the banner', async () => {
  const { replica } = await open('/', 1280, {
    writeRecords: () => Promise.reject(new ApiError(0, 'offline', 'no')),
  });
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
  await act(() => replica.save([]).catch(() => {}));
  expect(screen.getByRole('alert')).toHaveTextContent(copy.banner.offline);
});
