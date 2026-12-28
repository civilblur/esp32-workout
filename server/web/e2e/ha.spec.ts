/**
 * The Home Assistant screens in a real browser (plan 6e): Settings → HOME ASSISTANT and the web media bar in each of
 * their states, at 390, 768, 1024 and 1280 px, each drawn to a screenshot for a visual review. Its own server
 * (`sizes.ts`), so it runs alone. The records are real (written through the web API, synced over the real changes
 * channel); Home Assistant is not: the page's `/api/v1/ha*` requests are answered here, and the channel's `ha_status`
 * and `ha_state` frames come from here too (the server's own are held back). Nothing reaches a Home Assistant.
 *
 * Screenshots go to `HA_SHOTS_DIR` when it is set, else `test-results/ha-shots`, named `<width>-<page>-<state>.png`.
 */
import { randomBytes } from 'node:crypto';
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

import { expect, test, type APIRequestContext, type Page, type WebSocketRoute } from '@playwright/test';

import type { ChangesPage, HaOption, HaOptionKind, HaStatus, HaStatusReply } from '../src/api/types';
import { copy } from '../src/app/copy';
import { HA } from './sizes';

const USERNAME = 'e2e-ha';
const PASSWORD = process.env.E2E_PASSWORD!;
const SHOTS = process.env.HA_SHOTS_DIR ?? fileURLToPath(new URL('../test-results/ha-shots', import.meta.url));
const words = copy.homeAssistant;
const bar = copy.mediaBar;

const PLAYER = { entity_id: 'media_player.living_room', name: 'Living room speaker' };
const HA_SETTINGS = {
  media_player: PLAYER,
  presence_sensor: null,
  reference_light: null,
  reference_max_pct: 70,
  notify_action: 'notify.mobile_app_phone',
  auto_workout_music: false,
  ha_rest_alarm: 'speaker',
  ha_rest_alarm_voice: { entity_id: 'tts.piper', name: 'Piper' },
};
const id = (n: number) => `e2e0${String(n).padStart(28, '0')}`;
const TRIGGERS = [
  { id: id(1), data: { label: 'Shuffle playlist', entity_id: 'script.shuffle', order: 0, workout_music: false } },
  { id: id(2), data: { label: 'Workout music', entity_id: 'script.workout', order: 1, workout_music: true } },
  { id: id(3), data: { label: 'Lights down', entity_id: 'scene.lights_down', order: 2, workout_music: false } },
];

const option = (entity_id: string, name: string, state: string | null): HaOption => ({ entity_id, name, state });
const LISTS: Record<HaOptionKind, HaOption[]> = {
  media_player: [
    option('media_player.bedroom', 'Bedroom speaker', 'idle'),
    option('media_player.kitchen', 'Kitchen speaker', 'paused'),
    option(PLAYER.entity_id, PLAYER.name, 'playing'),
    option('media_player.office', 'Office speaker', 'unavailable'),
  ],
  light: [option('light.living_room', 'Living room lights', 'on')],
  presence: [option('binary_sensor.living_room', 'Living room presence', 'off')],
  notify: [option('notify.mobile_app_phone', 'mobile_app_phone', null), option('notify.notify', 'notify', null)],
  tts: [option('tts.piper', 'Piper', 'unknown')],
  action: [
    option('script.shuffle', 'Shuffle playlist', 'off'),
    option('script.workout', 'Workout playlist', 'off'),
    option('scene.lights_down', 'Lights down', 'unknown'),
  ],
};

const reply = (over: Partial<HaStatusReply> = {}): HaStatusReply => ({
  status: 'connected',
  url: 'http://192.168.1.20:8123',
  username: 'anna',
  from_env: false,
  env_error: null,
  ...over,
});
const LOGGED_OUT = reply({ status: 'logged_out', url: null, username: null });

/** Midnight City by M83 at 2:14 of 4:03, as Home Assistant reports it now. */
const midnightCity = (state: 'playing' | 'paused') => ({
  type: 'ha_state',
  entity_id: PLAYER.entity_id,
  state,
  attributes: {
    media_title: 'Midnight City',
    media_artist: 'M83',
    media_duration: 243,
    media_position: 134,
    media_position_updated_at: new Date().toISOString(),
    volume_level: 0.45,
  },
});

interface Answer {
  status: number;
  body?: unknown;
}

/** Home Assistant as this test plays it: the server's routes to it, and the channel's frames. */
class FakeHa {
  reply: HaStatusReply = reply();
  login: Answer = { status: 200, body: { result: 'logged_in' } };
  act: Answer = { status: 204 };
  private frames: { status: HaStatus; state: unknown } = { status: 'connected', state: midnightCity('playing') };
  private socket: WebSocketRoute | null = null;

  async install(page: Page): Promise<void> {
    await page.route(
      (url) => url.pathname === '/api/v1/ha' || url.pathname.startsWith('/api/v1/ha/'),
      async (route) => {
        const url = new URL(route.request().url());
        const answer = (a: Answer) =>
          a.body === undefined
            ? route.fulfill({ status: a.status })
            : route.fulfill({ status: a.status, contentType: 'application/json', body: JSON.stringify(a.body) });
        switch (url.pathname) {
          case '/api/v1/ha':
            return answer({ status: 200, body: this.reply });
          case '/api/v1/ha/options': {
            const kind = url.searchParams.get('kind') as HaOptionKind;
            return answer({ status: 200, body: { options: LISTS[kind] ?? [], fetched_at_ms: Date.now() } });
          }
          case '/api/v1/ha/login':
            return answer(this.login);
          case '/api/v1/ha/login/code':
            return answer({ status: 200, body: { result: 'logged_in' } });
          case '/api/v1/ha/session':
            return answer({ status: 204 });
          case '/api/v1/ha/actions':
            return answer(this.act);
          default:
            return answer({ status: 404, body: { error: 'not_found' } });
        }
      },
    );
    await page.routeWebSocket(/\/api\/v1\/stream$/, (ws) => {
      this.socket = ws;
      const server = ws.connectToServer();
      // The record sync stays the server's; its Home Assistant frames (it has no login) are left out.
      server.onMessage((message) => {
        const text = typeof message === 'string' ? message : message.toString();
        if (!text.includes('"type":"ha_')) ws.send(text);
      });
      this.sendFrames();
    });
  }

  /** The status (`GET /api/v1/ha` and the channel agree) and the player's state; sent at once on an open channel. */
  set(status: HaStatusReply, state: unknown = this.frames.state): void {
    this.reply = status;
    this.frames = { status: status.status, state };
    this.sendFrames();
  }

  private sendFrames(): void {
    if (!this.socket) return;
    this.socket.send(JSON.stringify({ type: 'ha_status', status: this.frames.status }));
    if (this.frames.state && this.frames.status === 'connected') this.socket.send(JSON.stringify(this.frames.state));
  }
}

const held = async (request: APIRequestContext) =>
  ((await (await request.get('/api/v1/changes?since=0&limit=500')).json()) as ChangesPage).records;

/**
 * Each record written over its stored one, or new; one stored with the same data is left as it is. Only for records
 * the web may write again (`ha_settings`, `trigger`): a logged session's or set's data may not change
 * (`protocol/README.md`, `logged_record`).
 */
async function upsert(request: APIRequestContext, records: { id: string; kind: string; data: object }[]) {
  const stored = await held(request);
  const changed = records.filter((r) => {
    const now = stored.find((h) => h.id === r.id);
    return !now || now.hidden || JSON.stringify(now.data) !== JSON.stringify(r.data);
  });
  if (changed.length === 0) return;
  const written = await request.post('/api/v1/records', {
    data: {
      records: changed.map((r) => ({
        ...r,
        hidden: false,
        base_change_no: stored.find((h) => h.id === r.id)?.change_no ?? 0,
      })),
    },
  });
  expect(written.ok(), await written.text()).toBe(true);
}

async function haSettingsId(request: APIRequestContext): Promise<string> {
  return (await held(request)).find((r) => r.kind === 'ha_settings')!.id;
}

/** A session started now with one set, written once per worker (each size's run): it runs for the session gap. */
let sessionWritten = false;

async function writeSession(request: APIRequestContext) {
  const routine = (await held(request)).find((r) => r.kind === 'routine' && !r.hidden)!;
  const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
  const sessionId = randomBytes(16).toString('hex');
  const atMs = Date.now();
  const at = new Date(atMs);
  const day = [at.getFullYear(), at.getMonth() + 1, at.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
  const written = await request.post('/api/v1/records', {
    data: {
      records: [
        { id: sessionId, kind: 'session', data: { routine_id: routine.id, variant: 1, started_at_ms: atMs, day } },
        {
          id: randomBytes(16).toString('hex'),
          kind: 'set',
          data: { session_id: sessionId, exercise_id: exercise, set_no: 1, weight_g: 10_000, reps: 8, logged_at_ms: atMs },
        },
      ].map((record) => ({ ...record, hidden: false, base_change_no: 0 })),
    },
  });
  expect(written.ok(), await written.text()).toBe(true);
}

/** The account (made by the first size, logged into by the others), the choices, and a session running now. */
async function prepare(page: Page) {
  const request = page.context().request;
  const made = await request.post('/api/v1/setup', {
    data: { username: USERNAME, password: PASSWORD, setup_token: process.env[HA.tokenVar] },
  });
  if (made.status() !== 201) {
    expect((await request.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } })).status()).toBe(200);
  }
  // Put back before each test: "no media player chosen" changes them.
  await upsert(request, [
    { id: await haSettingsId(request), kind: 'ha_settings', data: HA_SETTINGS },
    ...TRIGGERS.map((t) => ({ ...t, kind: 'trigger' })),
  ]);
  if (!sessionWritten) {
    await writeSession(request);
    sessionWritten = true;
  }
}

const width = () => test.info().project.use.viewport!.width;

async function shot(page: Page, pageName: string, state: string) {
  mkdirSync(SHOTS, { recursive: true });
  await page.screenshot({ path: join(SHOTS, `${width()}-${pageName}-${state}.png`), fullPage: true });
}

let ha: FakeHa;

test.beforeEach(async ({ page }) => {
  await prepare(page);
  ha = new FakeHa();
  await ha.install(page);
});

test.describe('Settings → HOME ASSISTANT', () => {
  const section = (page: Page) => page.locator('#home-assistant');

  async function open(page: Page, status: HaStatusReply) {
    ha.set(status);
    // A second open of the same address and `#` is no new load (the browser only scrolls to the `#`), so the page would
    // keep the status it read: load it again instead, and Settings reads the new one.
    if (new URL(page.url()).pathname === '/settings') await page.reload();
    else await page.goto('/settings#home-assistant');
    await expect(section(page).getByRole('heading', { name: words.title })).toBeVisible();
  }

  test('logged out: the form, wrong login, the two-factor step', async ({ page }) => {
    await open(page, LOGGED_OUT);
    const form = page.getByRole('form', { name: words.loginForm });
    await expect(form).toBeVisible();
    await shot(page, 'settings', 'logged-out');

    await form.getByRole('textbox', { name: words.url }).fill('http://192.168.1.20:8123');
    await form.getByRole('textbox', { name: words.username }).fill('anna');
    await form.getByLabel(words.password).fill('not the password');
    ha.login = { status: 401, body: { error: 'wrong_login', detail: '' } };
    await form.getByRole('button', { name: words.logIn }).click();
    await expect(form.getByText(words.wrongLogin)).toBeVisible();
    await shot(page, 'settings', 'wrong-login');

    await form.getByLabel(words.password).fill('the password');
    ha.login = { status: 200, body: { result: 'two_factor' } };
    await form.getByRole('button', { name: words.logIn }).click();
    await expect(page.getByRole('form', { name: words.codeForm })).toBeVisible();
    await shot(page, 'settings', 'two-factor');
  });

  test('connected: STATUS and the pickers, MEDIA PLAYER open', async ({ page }) => {
    await open(page, reply());
    await expect(section(page).getByText(words.statuses.connected)).toBeVisible();
    await shot(page, 'settings', 'connected');
    await section(page).getByRole('combobox', { name: words.mediaPlayer }).click();
    await expect(page.getByRole('option', { name: /Bedroom speaker/ })).toBeVisible();
    await shot(page, 'settings', 'picker');
  });

  test("the env login, and the env login refused", async ({ page }) => {
    await open(page, reply({ from_env: true }));
    await expect(section(page).getByText(words.envLine)).toBeVisible();
    await shot(page, 'settings', 'env-login');
    await open(page, reply({ status: 'logged_out', from_env: true, env_error: 'wrong_login' }));
    await expect(section(page).getByText(words.envReasons.wrong_login)).toBeVisible();
    await shot(page, 'settings', 'env-refused');
  });

  test('unreachable', async ({ page }) => {
    await open(page, reply({ status: 'unreachable' }));
    await expect(section(page).getByText(words.statuses.unreachable)).toBeVisible();
    await shot(page, 'settings', 'unreachable');
  });

  test('the trigger buttons, and the rest alarm on Speaker', async ({ page }) => {
    await open(page, reply());
    const list = section(page).getByRole('list', { name: words.triggers });
    await list.scrollIntoViewIfNeeded();
    await expect(list.getByRole('textbox', { name: words.labelOf('Workout music') })).toHaveValue('Workout music');
    await shot(page, 'settings', 'triggers');
    const speaker = section(page).getByText(words.restAlarmSpeaker(PLAYER.name));
    await speaker.scrollIntoViewIfNeeded();
    await expect(speaker).toBeVisible();
    await shot(page, 'settings', 'rest-alarm-speaker');
  });
});

test.describe('the media bar, in a session', () => {
  const region = (page: Page) => page.getByRole('region', { name: bar.label, exact: true });

  async function open(page: Page, path = '/session') {
    await page.goto(path);
    await expect(region(page)).toBeVisible();
    await expect(region(page).getByText('Midnight City')).toBeVisible();
  }

  test('playing, paused, unreachable, logged out', async ({ page }) => {
    await open(page);
    await shot(page, 'session', 'playing');
    ha.set(reply(), midnightCity('paused'));
    await expect(region(page).getByRole('button', { name: bar.playAt('2:14', '4:03') })).toBeVisible();
    await shot(page, 'session', 'paused');
    ha.set(reply({ status: 'unreachable' }));
    await expect(region(page).getByRole('link', { name: bar.cantReach })).toBeVisible();
    await shot(page, 'session', 'unreachable');
    ha.set(LOGGED_OUT);
    await expect(region(page).getByRole('link', { name: bar.logInFirst })).toBeVisible();
    await shot(page, 'session', 'logged-out');
  });

  test('a trigger tap Home Assistant could not run', async ({ page }) => {
    await open(page);
    ha.act = { status: 502, body: { error: 'ha_refused', detail: 'Bad Request' } };
    await region(page).getByRole('button', { name: 'Workout music', exact: true }).click();
    await expect(region(page).getByText(bar.notRun)).toBeVisible();
    await shot(page, 'session', 'failed-tap');
  });

  test('More music controls open', async ({ page }) => {
    await open(page);
    const more = region(page).getByRole('button', { name: bar.more });
    await more.click();
    await expect(page.getByRole('menu', { name: bar.more })).toBeVisible();
    await shot(page, 'session', 'more');
  });

  test('no media player chosen', async ({ page }) => {
    await open(page);
    const request = page.context().request;
    await upsert(request, [
      { id: await haSettingsId(request), kind: 'ha_settings', data: { ...HA_SETTINGS, media_player: null } },
    ]);
    if (width() < 600) {
      // A phone: the tab bar comes back.
      await expect(region(page)).toBeHidden();
      await expect(page.getByRole('navigation', { name: copy.nav.main })).toBeVisible();
    } else {
      await expect(region(page).getByRole('link', { name: bar.choosePlayer })).toBeVisible();
    }
    await shot(page, 'session', 'no-player');
  });

  test('the phone session page: the chevron back, the bar in the tab bar’s place', async ({ page }) => {
    test.skip(width() >= 600, 'a phone only');
    await open(page);
    await expect(page.getByRole('link', { name: copy.session.homeLabel })).toBeVisible();
    await expect(page.getByRole('navigation', { name: copy.nav.main })).toBeHidden();
    await shot(page, 'session', 'chevron');
  });

  test('the desktop Dashboard with the bar', async ({ page }) => {
    test.skip(width() < 1280, 'the desktop only');
    await open(page, '/');
    await expect(page.getByRole('heading', { level: 1, name: copy.dashboard.title })).toBeVisible();
    await shot(page, 'dashboard', 'playing');
  });
});
