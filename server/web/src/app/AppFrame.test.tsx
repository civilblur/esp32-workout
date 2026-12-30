import { act, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../test/fakeApi';
import { setTestWidth } from '../../test/setup';
import { seedRecords } from '../../test/snapshot';
import { ApiError, type ApiClient } from '../api/client';
import type { DeviceRow, PulledRecord } from '../api/types';
import { SbProvider } from '../ds';
import { memoryStore } from '../model/localStore';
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

async function open(path: string, width = 1280, overrides: Partial<ApiClient> = {}, store = memoryStore()) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const api = fakeApi({ devices: () => Promise.resolve([device(1, at(24, 7, 30))]), ...overrides });
  vi.setSystemTime(NOW);
  const replica = new Replica(api, { store });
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

afterEach(() => {
  vi.useRealTimers();
  history.replaceState(null, '', '/');
});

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

test.each([
  ['on disk', true, copy.frame.logOutKept],
  ['in memory', false, copy.frame.logOutKeptInTab],
])('LOG OUT with a write waiting %s says how long it is kept', async (_, durable, kept) => {
  const store = { ...memoryStore(), durable };
  await store.putPending({ id: '1'.padStart(32, '0'), kind: 'set', patch: {}, rev: 1, queuedAtMs: 1 });
  const offline = () => Promise.reject(new ApiError(0, 'offline', 'no'));
  const { user } = await open('/', 1280, { writeRecords: offline }, store);
  await user.click(screen.getByRole('button', { name: copy.frame.logOut }));
  expect(screen.getByRole('alertdialog')).toHaveAccessibleDescription(kept);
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

test('below 900 px the session page has the banner over its list, so its coming moves no control under a finger', async () => {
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
  // One banner, inside the room over LOG SET, before the list: none at the foot under LOG SET.
  const banners = document.querySelectorAll('[data-placement]');
  expect(banners).toHaveLength(1);
  const banner = banners[0]!;
  expect(banner).toHaveAttribute('data-placement', 'top');
  expect(page.contains(banner)).toBe(true);
  const stacked = page.querySelector('[data-layout="stacked"]')!;
  expect(stacked.firstElementChild!.contains(banner)).toBe(true);
  const list = screen.getByRole('list', { name: copy.session.exercisesLabel });
  expect(banner.compareDocumentPosition(list) & Node.DOCUMENT_POSITION_FOLLOWING).toBeTruthy();
  expect(banner).not.toHaveClass('sticky');
});

test('wide, and on every other page, the banner stands at the foot of the window, a short page too', async () => {
  const changes = vi
    .fn<ApiClient['changes']>()
    .mockResolvedValueOnce({ records: seedRecords, next: 9999, more: false, db_id: 'd' })
    .mockRejectedValue(new ApiError(0, 'offline', 'no'));
  const { replica } = await open('/', 390, { changes });
  await act(() => replica.refresh().catch(() => {}));
  const banner = document.querySelector('[data-placement]')!;
  expect(banner).toHaveAttribute('data-placement', 'foot');
  // The last of a column at least the scroller's height, pushed to its end.
  expect(banner).toHaveClass('sticky', 'bottom-0', 'mt-auto', 'flex-none');
  expect(banner.parentElement).toHaveClass('flex', 'min-h-full', 'flex-col');
  expect(banner.parentElement!.parentElement).toHaveAttribute('data-component', 'SbScroll');
});

test('a save that does not reach the server shows the banner', async () => {
  const { replica } = await open('/', 1280, {
    writeRecords: () => Promise.reject(new ApiError(0, 'offline', 'no')),
  });
  expect(screen.queryByRole('alert')).not.toBeInTheDocument();
  await act(() => replica.save([]).catch(() => {}));
  expect(screen.getByRole('alert')).toHaveTextContent(copy.banner.offline);
});

describe('the session pill', () => {
  const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine B')!;
  const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
  const record = (no: number, kind: string, data: Record<string, unknown>): PulledRecord => ({
    id: String(no).padStart(32, '0'),
    kind,
    changed_at_ms: NOW,
    approx: false,
    writer: 'w',
    hidden: false,
    data,
    change_no: 1000 + no,
  });
  /** Routine B's variant B1, its one set a minute ago. */
  const running = [
    record(1, 'session', { routine_id: routine.id, variant: 1, started_at_ms: NOW - 60_000, day: '2026-12-24' }),
    record(2, 'set', {
      session_id: '1'.padStart(32, '0'),
      exercise_id: exercise,
      set_no: 1,
      weight_g: 10_000,
      reps: 10,
      logged_at_ms: NOW - 60_000,
    }),
  ];
  const records = { records: [...seedRecords, ...running], next: 9999, more: false, db_id: 'd' };
  const changes = () => Promise.resolve(records);
  const name = 'Running session, Routine B, variant B1';
  const pill = () => screen.queryByRole('link', { name });

  test.each(['/', '/stats', '/routines', '/exercises', '/equipment', '/settings', '/nope'])(
    'shows on every page while a session runs (%s): wide, the first menu item',
    async (path) => {
      await open(path, 1280, { changes });
      expect(links()[0]).toBe(pill());
      expect(pill()).toHaveTextContent('Routine B · B1');
      expect(pill()).toHaveAttribute('href', '/session');
      expect(pill()).not.toHaveAttribute('aria-current');
    },
  );

  test("phone: the top bar's end, and a tap opens the session page", async () => {
    const { user } = await open('/', 390, { changes });
    const end = pill()!.closest('[data-part="end"]')!;
    expect(end.closest('[data-part="bar"]')).toBeInTheDocument();
    expect(end.lastElementChild).toBe(pill());
    expect(within(nav()).queryByRole('link', { name })).not.toBeInTheDocument();
    await user.click(pill()!);
    expect(location.pathname).toBe('/session');
  });

  test('phone: it has the variant alone for a bar with no room for its words', async () => {
    await open('/routines', 390, { changes });
    expect(pill()!.querySelector('[data-part="pill-short"]')).toHaveTextContent(/^B1$/);
    expect(pill()!.closest('[data-part="bar"]')).toHaveAttribute('data-actions', 'true');
  });

  test.each(['/routines', '/equipment', '/more'])('phone: on %s too', async (path) => {
    await open(path, 390, { changes });
    expect(pill()).toBeInTheDocument();
  });

  test('wide, the session page marks it current', async () => {
    await open('/session', 1280, { changes });
    expect(currentLink()).toBe(pill());
  });

  test("not in the phone session page's header", async () => {
    await open('/session', 390, { changes });
    expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('Routine B');
    expect(pill()).not.toBeInTheDocument();
  });

  test("phone: another routine's session page keeps it, as its header names that routine", async () => {
    const other = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine A')!;
    const { user } = await open(`/session?routine=${other.id}&variant=1`, 390, { changes });
    expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('Routine A');
    expect(pill()!.closest('[data-part="bar"]')).toBeInTheDocument();
    await user.click(pill()!);
    expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent('Routine B');
    expect(pill()).not.toBeInTheDocument();
  });

  test.each([1280, 390])('%i px: none without a running session', async (width) => {
    await open('/', width);
    expect(screen.queryByRole('link', { name: /^Running session/ })).not.toBeInTheDocument();
  });

  test.each([1280, 390])('%i px: it goes when the gap passes', async (width) => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'Date'] });
    await open('/equipment', width, { changes });
    expect(pill()).toBeInTheDocument();
    await act(() => vi.advanceTimersByTimeAsync(2 * 3_600_000));
    expect(pill()).not.toBeInTheDocument();
  });

  test('of a routine with no exercise left: it says so, and takes no tap', async () => {
    const exercises = new Set(seedRecords.filter((r) => r.kind === 'exercise').map((r) => r.id));
    const hidden = records.records.map((r) =>
      r.id === routine.id || exercises.has(r.id) ? { ...r, hidden: true } : r,
    );
    await open('/', 1280, { changes: () => Promise.resolve({ ...records, records: hidden }) });
    expect(within(nav()).getByText('Routine B · B1')).toBeInTheDocument();
    expect(pill()).not.toBeInTheDocument();
  });
});
