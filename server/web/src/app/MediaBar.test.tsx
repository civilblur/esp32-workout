/** The web media bar in the app's shell (GLOSSARY "Web media bar"; owner 2026-12-27, rulings R6, R19, R30). */
import { act, fireEvent, render, screen, within } from '@testing-library/react';
import userEvent from '@testing-library/user-event';

import { fakeApi } from '../../test/fakeApi';
import { FakeSocket } from '../../test/fakeSocket';
import { setTestWidth } from '../../test/setup';
import { seedRecords } from '../../test/snapshot';
import { ApiError } from '../api/client';
import type { HaApi } from '../api/ha';
import type { PulledRecord } from '../api/types';
import { SbProvider } from '../ds';
import { memoryStore } from '../model/localStore';
import { SEED_HA_SETTINGS_ID } from '../model/records';
import { Replica } from '../model/replica';
import { ReplicaProvider } from '../model/ReplicaProvider';
import { AppFrame } from './AppFrame';
import { AppServicesProvider } from './context';
import { copy } from './copy';
import { fakeHa, status } from './pages/settings/renderHa.test-helper';

const NOW = new Date(2026, 11, 24, 12, 0).getTime();
const PLAYER = 'media_player.living_room';
const words = copy.mediaBar;

let no = 0;
const record = (kind: string, data: Record<string, unknown>, id = String(++no).padStart(32, '0')): PulledRecord => ({
  id,
  kind,
  changed_at_ms: NOW,
  approx: false,
  writer: 'w',
  hidden: false,
  data,
  change_no: 1000 + no,
});

const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine B')!;
const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
/** Routine B's B1, its one set a minute ago. */
const running = () => {
  const session = record('session', { routine_id: routine.id, variant: 1, started_at_ms: NOW - 60_000, day: '2026-12-24' });
  return [
    session,
    record('set', {
      session_id: session.id,
      exercise_id: exercise,
      set_no: 1,
      weight_g: 10_000,
      reps: 10,
      logged_at_ms: NOW - 60_000,
    }),
  ];
};

const haSettings = (mediaPlayer: string | null, more: Record<string, unknown> = {}) =>
  record(
    'ha_settings',
    {
      ...more,
      media_player: mediaPlayer && { entity_id: mediaPlayer, name: 'Living room speaker' },
      presence_sensor: null,
      reference_light: null,
      reference_max_pct: 70,
      notify_action: null,
      auto_workout_music: false,
    },
    SEED_HA_SETTINGS_ID,
  );

const trigger = (label: string, entityId: string, order: number, workoutMusic = false) =>
  record('trigger', { label, entity_id: entityId, order, workout_music: workoutMusic });

const triggers = () => [
  trigger('Shuffle playlist', 'script.shuffle', 0),
  trigger('Workout music', 'script.workout', 1, true),
];

interface Options {
  width?: number;
  session?: boolean;
  player?: string | null;
  withTriggers?: boolean;
  ha?: HaApi;
  /** More `ha_settings` keys (the media entities). */
  settings?: Record<string, unknown>;
}

async function open(path: string, { width = 1280, session = false, player = PLAYER, withTriggers = true, ha = fakeHa(), settings = {} }: Options = {}) {
  setTestWidth(width);
  history.replaceState(null, '', path);
  const records = [
    ...seedRecords.filter((r) => r.kind !== 'ha_settings'),
    haSettings(player, settings),
    ...(withTriggers ? triggers() : []),
    ...(session ? running() : []),
  ];
  const api = fakeApi({ changes: () => Promise.resolve({ records, next: 9999, more: false, db_id: 'd'.repeat(32) }) });
  vi.setSystemTime(NOW);
  const replica = new Replica(api, { store: memoryStore() });
  await replica.load();
  render(
    <SbProvider>
      <AppServicesProvider api={api} ha={ha} now={() => NOW}>
        <ReplicaProvider replica={replica}>
          <AppFrame username="alex" onLogOut={() => {}} />
        </ReplicaProvider>
      </AppServicesProvider>
    </SbProvider>,
  );
  await act(async () => {});
  const socket = FakeSocket.last();
  act(() => socket.open());
  const send = (message: unknown) => act(() => socket.send(message));
  return { user: userEvent.setup(), ha, send };
}

const bar = () => screen.queryByRole('region', { name: words.label });
const tabs = () => screen.queryByRole('navigation', { name: copy.nav.main });
const midnightCity = {
  type: 'ha_state',
  entity_id: PLAYER,
  state: 'playing',
  attributes: {
    media_title: 'Midnight City',
    media_artist: 'M83',
    media_duration: 243,
    media_position: 134,
    media_position_updated_at: new Date(NOW).toISOString(),
    volume_level: 0.45,
  },
};
const connected = { type: 'ha_status', status: 'connected' };

afterEach(() => {
  vi.useRealTimers();
  history.replaceState(null, '', '/');
});

describe('where it shows', () => {
  test('desktop (1280): at the foot, out of a workout too', async () => {
    await open('/stats');
    expect(bar()).toBeInTheDocument();
  });

  test('desktop: no bar while neither a media player nor a trigger button is stored (R19)', async () => {
    await open('/', { player: null, withTriggers: false, session: true });
    expect(bar()).toBeNull();
  });

  test('desktop: a trigger button alone brings it', async () => {
    await open('/', { player: null });
    expect(bar()).toBeInTheDocument();
  });

  test('tablet, menu rail (1024): only while a session runs, on every page', async () => {
    await open('/stats', { width: 1024 });
    expect(bar()).toBeNull();
  });

  test('tablet, menu rail (1024): in a workout, at the foot beside the rail', async () => {
    await open('/stats', { width: 1024, session: true });
    expect(bar()).toBeInTheDocument();
    expect(tabs()).toBeInTheDocument();
  });

  test('tablet (768): out of a workout, the tab bar alone', async () => {
    await open('/', { width: 768 });
    expect(bar()).toBeNull();
    expect(tabs()).toBeInTheDocument();
  });

  test('tablet (768): in a workout, above the tab bar, both shown', async () => {
    await open('/stats', { width: 768, session: true });
    expect(bar()).toBeInTheDocument();
    expect(bar()!.closest('[data-part="media-bar"]')!.nextElementSibling).toBe(tabs());
  });

  test('tablet: R19, nothing stored, no bar in a workout either', async () => {
    await open('/', { width: 768, session: true, player: null, withTriggers: false });
    expect(bar()).toBeNull();
  });

  test("phone (390): in a workout, on the session page, the bar takes the tab bar's place", async () => {
    await open('/session', { width: 390, session: true });
    expect(bar()).toBeInTheDocument();
    expect(tabs()).toBeNull();
  });

  test('phone: in a workout, every other page keeps its tab bar and has no bar', async () => {
    await open('/', { width: 390, session: true });
    expect(bar()).toBeNull();
    expect(tabs()).toBeInTheDocument();
  });

  test('phone: out of a workout, the session page keeps its tab bar', async () => {
    await open('/session', { width: 390 });
    expect(bar()).toBeNull();
    expect(tabs()).toBeInTheDocument();
  });

  // Owner 2026-12-29: "display when you're inside a routine like how you already show it even before a logged set on
  // the board version".
  test("phone: a routine open, not started, the bar takes the tab bar's place", async () => {
    const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine A')!;
    await open(`/session?routine=${routine.id}&variant=1`, { width: 390 });
    expect(bar()).toBeInTheDocument();
    expect(tabs()).toBeNull();
  });

  test("phone: another routine's session page, not started, has the bar too while a session runs", async () => {
    const other = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine A')!;
    await open(`/session?routine=${other.id}&variant=1`, { width: 390, session: true });
    expect(bar()).toBeInTheDocument();
    expect(tabs()).toBeNull();
  });

  test('tablet (768): a routine open, not started, the bar above the tab bar', async () => {
    const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine A')!;
    await open(`/session?routine=${routine.id}&variant=1`, { width: 768 });
    expect(bar()).toBeInTheDocument();
    expect(tabs()).toBeInTheDocument();
  });

  test('tablet (768): nothing stored, no bar on a routine either', async () => {
    const routine = seedRecords.find((r) => r.kind === 'routine' && r.data.name === 'Routine A')!;
    await open(`/session?routine=${routine.id}&variant=1`, { width: 768, player: null, withTriggers: false });
    expect(bar()).toBeNull();
  });

  test.each([
    // [width, in a workout, page, shown]
    [599, true, '/stats', false],
    [600, true, '/stats', true],
    [599, true, '/session', true],
    [899, true, '/stats', true],
    [900, true, '/stats', true],
    [900, false, '/stats', false],
    [1279, false, '/stats', false],
    [1280, false, '/stats', true],
    [1279, true, '/stats', true],
  ] as const)('at the breakpoint edges: %i px, in a workout %s, %s → bar %s', async (width, session, path, shown) => {
    await open(path, { width, session });
    expect(bar() !== null).toBe(shown);
  });

  test('phone: no media player chosen, the tab bar comes back in a workout', async () => {
    await open('/session', { width: 390, session: true, player: null });
    expect(bar()).toBeNull();
    expect(tabs()).toBeInTheDocument();
  });
});

describe("the session page's back on a phone", () => {
  test('the chevron alone, 44 × 44, named from copy, and it goes to HOME', async () => {
    const { user } = await open('/session', { width: 390, session: true });
    const back = screen.getByRole('link', { name: copy.session.homeLabel });
    expect(back).toHaveAttribute('data-label-hidden');
    expect(back).not.toHaveTextContent(copy.session.home);
    expect(back).toHaveAttribute('href', '/');
    await user.click(back);
    expect(location.pathname).toBe('/');
    expect(screen.getByRole('heading', { level: 1 })).toHaveTextContent(copy.dashboard.title);
  });
});

describe('what it shows', () => {
  test('an ha_state playing Midnight City: the bar shows it', async () => {
    const { send } = await open('/');
    send(connected);
    send(midnightCity);
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();
    expect(within(bar()!).getByText('M83')).toBeInTheDocument();
    expect(within(bar()!).getByRole('button', { name: words.pauseAt('2:14', '4:03') })).toBeInTheDocument();
  });

  test('play/pause, next, previous and volume go to Home Assistant through the server', async () => {
    const { send, ha, user } = await open('/');
    send(connected);
    send(midnightCity);
    await user.click(screen.getByRole('button', { name: words.pauseAt('2:14', '4:03') }));
    await user.click(screen.getByRole('button', { name: words.next }));
    await user.click(screen.getByRole('button', { name: words.previous }));
    fireEvent.change(screen.getByRole('slider', { name: words.volume }), { target: { value: '60' } });
    expect(vi.mocked(ha.act).mock.calls.map(([action]) => action)).toEqual([
      { action: 'media', entity_id: PLAYER, command: 'play_pause' },
      { action: 'media', entity_id: PLAYER, command: 'next' },
      { action: 'media', entity_id: PLAYER, command: 'previous' },
      { action: 'media', entity_id: PLAYER, command: 'volume', volume_pct: 60 },
    ]);
  });

  // GLOSSARY "Media entities" (owner 2026-12-29).
  test('with a playback control and a volume control: commands and the volume go to them, the level from the volume control', async () => {
    const { send, ha, user } = await open('/', {
      settings: {
        media_control: { entity_id: 'media_player.group', name: 'Group' },
        media_volume: { entity_id: 'media_player.amp', name: 'Amp' },
      },
    });
    send(connected);
    send(midnightCity);
    expect(screen.getByRole('slider', { name: words.volume })).not.toHaveValue('45');  // the amp not heard yet
    send({ type: 'ha_state', entity_id: 'media_player.amp', state: 'on', attributes: { volume_level: 0.3 } });
    expect(screen.getByRole('slider', { name: words.volume })).toHaveValue('30');
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();  // the media player's song
    await user.click(screen.getByRole('button', { name: words.pauseAt('2:14', '4:03') }));
    await user.click(screen.getByRole('button', { name: words.next }));
    await user.click(screen.getByRole('button', { name: words.previous }));
    fireEvent.change(screen.getByRole('slider', { name: words.volume }), { target: { value: '60' } });
    expect(vi.mocked(ha.act).mock.calls.map(([action]) => action)).toEqual([
      { action: 'media', entity_id: 'media_player.group', command: 'play_pause' },
      { action: 'media', entity_id: 'media_player.group', command: 'next' },
      { action: 'media', entity_id: 'media_player.group', command: 'previous' },
      { action: 'media', entity_id: 'media_player.amp', command: 'volume', volume_pct: 60 },
    ]);
  });

  test('no optimistic playing: after play/pause the bar shows what Home Assistant said', async () => {
    const { send, user } = await open('/');
    send(connected);
    send(midnightCity);
    await user.click(screen.getByRole('button', { name: words.pauseAt('2:14', '4:03') }));
    expect(screen.getByRole('button', { name: words.pauseAt('2:14', '4:03') })).toBeInTheDocument();
    send({ ...midnightCity, state: 'paused' });
    expect(screen.getByRole('button', { name: words.playAt('2:14', '4:03') })).toBeInTheDocument();
  });

  test('media bar returns after ha_status connected', async () => {
    const { send } = await open('/');
    send({ type: 'ha_status', status: 'unreachable' });
    const notice = within(bar()!).getByRole('link', { name: words.cantReach });
    expect(notice).toHaveAttribute('href', '/settings#home-assistant');
    expect(within(bar()!).getByRole('button', { name: words.next })).toBeDisabled();
    send(connected);
    send(midnightCity);
    expect(within(bar()!).queryByRole('link', { name: words.cantReach })).toBeNull();
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();
    expect(within(bar()!).getByRole('button', { name: words.next })).toBeEnabled();
  });

  test('logged out: "Log in to Home Assistant first", a link to Settings', async () => {
    const { send } = await open('/', { ha: fakeHa({ status: vi.fn(() => Promise.resolve(status({ status: 'logged_out' }))) }) });
    send({ type: 'ha_status', status: 'logged_out' });
    expect(within(bar()!).getByRole('link', { name: words.logInFirst })).toHaveAttribute('href', '/settings#home-assistant');
    // Off, the trigger buttons leave the bar: the notice takes their room.
    expect(within(bar()!).queryByRole('button', { name: 'Workout music' })).toBeNull();
  });

  test('connecting: "Connecting…" first, over the chosen player, every control off', async () => {
    const { send } = await open('/', { ha: fakeHa({ status: vi.fn(() => Promise.resolve(status({ status: 'connecting' }))) }) });
    send({ type: 'ha_status', status: 'connecting' });
    expect(within(bar()!).getByText(words.connecting)).toHaveAttribute('data-part', 'title');
    expect(within(bar()!).getByText('Living room speaker')).toHaveAttribute('data-part', 'description');
    expect(within(bar()!).getByRole('button', { name: words.play })).toBeDisabled();
  });

  test("the server's own login refused: says so", async () => {
    const refused = status({ status: 'logged_out', from_env: true, env_error: 'wrong_login' });
    const { send } = await open('/', { ha: fakeHa({ status: vi.fn(() => Promise.resolve(refused)) }) });
    send({ type: 'ha_status', status: 'logged_out' });
    await act(async () => {});
    expect(within(bar()!).getByRole('link', { name: words.envRefused })).toBeInTheDocument();
  });

  test('no media player chosen: the off notice says so, and the trigger buttons still work', async () => {
    const { send, ha, user } = await open('/', { player: null });
    send(connected);
    expect(within(bar()!).getByRole('link', { name: words.choosePlayer })).toHaveAttribute('href', '/settings#home-assistant');
    expect(within(bar()!).getByRole('button', { name: words.play })).toBeDisabled();
    await user.click(within(bar()!).getByRole('button', { name: 'Shuffle playlist' }));
    expect(ha.act).toHaveBeenCalledWith({ action: 'trigger', entity_id: 'script.shuffle' });
  });
});

describe('the changes channel lost', () => {
  test('the bar is off: its live state dropped, its controls disabled', async () => {
    const { send } = await open('/');
    send(connected);
    send(midnightCity);
    expect(within(bar()!).getByRole('button', { name: words.next })).toBeEnabled();
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    // The drop asks the server at once (F18): its answer lands within the act.
    await act(async () => FakeSocket.last().drop());
    // A second's grace first: a channel that opens again at once keeps the bar.
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();
    act(() => vi.advanceTimersByTime(1000));
    expect(within(bar()!).queryByText('Midnight City')).toBeNull();
    expect(within(bar()!).getByRole('button', { name: words.next })).toBeDisabled();
    // No position any more: nothing counts on.
    expect(within(bar()!).getByRole('button', { name: words.play })).toBeDisabled();
    expect(within(bar()!).queryByRole('button', { name: words.pauseAt('2:14', '4:03') })).toBeNull();
  });

  test("a change of env_error alone shows once the stream opens again, read once", async () => {
    let reply = status({ status: 'logged_out', from_env: true, env_error: null });
    const ha = fakeHa({ status: vi.fn(() => Promise.resolve(reply)) });
    const { send } = await open('/', { ha });
    send({ type: 'ha_status', status: 'logged_out' });
    await act(async () => {});
    expect(within(bar()!).getByRole('link', { name: words.logInFirst })).toBeInTheDocument();
    // The server's own login is refused at a restart: the status stays logged_out, so no ha_status frame says it.
    reply = status({ status: 'logged_out', from_env: true, env_error: 'wrong_login' });
    act(() => FakeSocket.last().drop());
    act(() => window.dispatchEvent(new Event('online')));
    const socket = FakeSocket.last();
    act(() => socket.open());
    const before = vi.mocked(ha.status).mock.calls.length;
    await act(async () => socket.send({ type: 'ha_status', status: 'logged_out' }));
    expect(within(bar()!).getByRole('link', { name: words.envRefused })).toBeInTheDocument();
    expect(ha.status).toHaveBeenCalledTimes(before + 1);
    // Not read again by itself, nor by a later frame of the same stream.
    await act(async () => {});
    await act(async () => socket.send({ type: 'ha_status', status: 'logged_out' }));
    expect(ha.status).toHaveBeenCalledTimes(before + 1);
  });
});

describe('a return to the tab (the channel opened again)', () => {
  test('the bar keeps its state: it does not blink off', async () => {
    const { send } = await open('/');
    send(connected);
    send(midnightCity);
    act(() => window.dispatchEvent(new Event('online')));
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();
    expect(within(bar()!).getByRole('button', { name: words.next })).toBeEnabled();
    act(() => FakeSocket.last().open());
    expect(within(bar()!).getByText('Midnight City')).toBeInTheDocument();
  });

  test('Settings takes the new status even when its read fails', async () => {
    const ha = fakeHa();
    const { send } = await open('/settings', { ha });
    send(connected);
    expect(await screen.findByText(copy.homeAssistant.statuses.connected)).toBeInTheDocument();
    vi.mocked(ha.status).mockImplementation(() => Promise.reject(new ApiError(0, 'offline', 'x')));
    const before = vi.mocked(ha.status).mock.calls.length;
    act(() => window.dispatchEvent(new Event('online')));
    const socket = FakeSocket.last();
    act(() => socket.open());
    await act(async () => socket.send({ type: 'ha_status', status: 'unreachable' }));
    expect(screen.getByText(copy.homeAssistant.statuses.unreachable)).toBeInTheDocument();
    // Read again once, as the first status of a channel opened again; it failed, and the status stays.
    expect(ha.status).toHaveBeenCalledTimes(before + 1);
  });
});

describe('trigger buttons', () => {
  test('a tap runs it: Sending…, then Done', async () => {
    let answer: () => void = () => {};
    const ha = fakeHa({ act: vi.fn(() => new Promise<void>((resolve) => (answer = resolve))) });
    const { send, user } = await open('/', { ha });
    send(connected);
    send(midnightCity);
    await user.click(within(bar()!).getByRole('button', { name: 'Workout music' }));
    expect(ha.act).toHaveBeenCalledExactlyOnceWith({ action: 'trigger', entity_id: 'script.workout' });
    expect(within(bar()!).getByText(words.sending)).toBeInTheDocument();
    expect(within(bar()!).getByRole('button', { name: 'Workout music' })).toHaveAttribute('aria-busy', 'true');
    await act(async () => answer());
    expect(within(bar()!).getByText(words.done)).toBeInTheDocument();
  });

  test('a 503: the whole bar turns unreachable', async () => {
    const ha = fakeHa({ act: vi.fn(() => Promise.reject(new ApiError(503, 'ha_unreachable', 'x'))) });
    const { send, user } = await open('/', { ha });
    send(connected);
    send(midnightCity);
    await user.click(within(bar()!).getByRole('button', { name: 'Workout music' }));
    expect(within(bar()!).getByRole('link', { name: words.cantReach })).toBeInTheDocument();
    // Off, the trigger buttons leave the bar for the notice.
    expect(within(bar()!).queryByRole('button', { name: 'Shuffle playlist' })).toBeNull();
  });

  test('Home Assistant took it and could not run it: the "not run" line in warn, the button outlined', async () => {
    const ha = fakeHa({ act: vi.fn(() => Promise.reject(new ApiError(502, 'ha_refused', 'Bad Request'))) });
    const { send, user } = await open('/', { ha });
    send(connected);
    send(midnightCity);
    await user.click(within(bar()!).getByRole('button', { name: 'Workout music' }));
    expect(within(bar()!).getByText(words.notRun)).toHaveAttribute('data-tone', 'warning');
    expect(within(bar()!).getByText('Workout music', { selector: '[data-part="song"] *' })).toBeInTheDocument();
    expect(within(bar()!).getByRole('button', { name: 'Workout music' })).toHaveAttribute('data-failed');
    expect(within(bar()!).queryByText('Midnight City')).toBeNull();
  });
});

describe('a tap Home Assistant did not run', () => {
  test.each([
    ['409: no login, dim, as a to-do', new ApiError(409, 'ha_logged_out', 'x'), words.logInFirst],
    ['no answer from the server: dim', new ApiError(0, 'offline', 'x'), words.serverAway],
  ])('%s, and no warn outline', async (_name, error, line) => {
    const ha = fakeHa({ act: vi.fn(() => Promise.reject(error)) });
    const { send, user } = await open('/', { ha });
    send(connected);
    send(midnightCity);
    await user.click(within(bar()!).getByRole('button', { name: 'Workout music' }));
    expect(within(bar()!).getByText(line)).toHaveAttribute('data-tone', 'description');
    expect(within(bar()!).getByRole('button', { name: 'Workout music' })).not.toHaveAttribute('data-failed');
  });
});

test('an off notice leads to Settings → HOME ASSISTANT and scrolls it into view', async () => {
  const scrolled = vi.fn();
  Element.prototype.scrollIntoView = scrolled;
  const { send, user } = await open('/stats');
  send({ type: 'ha_status', status: 'unreachable' });
  await user.click(within(bar()!).getByRole('link', { name: words.cantReach }));
  expect(location.pathname).toBe('/settings');
  expect(location.hash).toBe('#home-assistant');
  const section = document.getElementById('home-assistant');
  expect(section).toHaveTextContent(copy.homeAssistant.title);
  expect(scrolled.mock.contexts).toContain(section);
  delete (Element.prototype as Partial<Element>).scrollIntoView;
});

test('Settings goes live too: ha_status feeds its STATUS', async () => {
  const { send } = await open('/settings');
  expect(await screen.findByText(copy.homeAssistant.statuses.connected)).toBeInTheDocument();
  send({ type: 'ha_status', status: 'unreachable' });
  expect(screen.getByText(copy.homeAssistant.statuses.unreachable)).toBeInTheDocument();
});
