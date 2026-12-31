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

import { expect, test, type APIRequestContext, type Locator, type Page, type WebSocketRoute } from '@playwright/test';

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

/** More than fit beside the song at 1280: for More music controls on a wide bar. Hidden again by `prepare`. */
const MANY = ['Garage door', 'Front porch lights', 'Living room fan boost', 'Cool down scene', 'Bedroom blinds'].map(
  (label, i) => ({
    id: id(10 + i),
    kind: 'trigger',
    data: { label, entity_id: `script.extra_${i}`, order: 3 + i, workout_music: false },
  }),
);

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
  // The env login in use means one is set.
  env_login: over.env_login ?? over.from_env ?? false,
  env_username: over.env_username ?? null,
  env_login_blocked: over.env_login_blocked ?? false,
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

/** A promise let go by hand: an answer held back while a screenshot shows the wait. */
function heldBack() {
  let release = () => {};
  const promise = new Promise<void>((resolve) => {
    release = resolve;
  });
  return { promise, release };
}

/** Home Assistant as this test plays it: the server's routes to it, and the channel's frames. */
class FakeHa {
  reply: HaStatusReply = reply();
  login: Answer = { status: 200, body: { result: 'logged_in' } };
  code: Answer = { status: 200, body: { result: 'logged_in' } };
  act: Answer = { status: 204 };
  /** Answers held back until let go: LOGGING IN…, a trigger tap's Sending…, TRYING…. */
  hold: { login?: Promise<void>; act?: Promise<void>; retry?: Promise<void> } = {};
  retries = 0;
  /** The bodies of SEND TEST (`POST /api/v1/ha/rest-alarm-test`). */
  restAlarmTests: Record<string, unknown>[] = [];
  restAlarmStops: Record<string, unknown>[] = [];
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
            await this.hold.login;
            return answer(this.login);
          case '/api/v1/ha/login/code':
            return answer(this.code);
          case '/api/v1/ha/session':
            return answer({ status: 204 });
          case '/api/v1/ha/retry':
            this.retries++;
            await this.hold.retry;
            return answer({ status: 200, body: { result: 'tried' } });
          case '/api/v1/ha/actions':
            await this.hold.act;
            return answer(this.act);
          case '/api/v1/ha/rest-alarm-test':
            this.restAlarmTests.push(route.request().postDataJSON() as Record<string, unknown>);
            return answer({ status: 204 });
          case '/api/v1/ha/rest-alarm-test/stop':
            this.restAlarmStops.push(route.request().postDataJSON() as Record<string, unknown>);
            return answer({ status: 204 });
          default:
            return answer({ status: 404, body: { error: 'not_found' } });
        }
      },
    );
    // The app opens the stream with `?live=1` (the shared live state): the query must match too.
    await page.routeWebSocket(/\/api\/v1\/stream(\?.*)?$/, (ws) => {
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
  // Put back before each test: "no media player chosen" changes them, More music controls adds `MANY`.
  await upsert(request, [
    { id: await haSettingsId(request), kind: 'ha_settings', data: HA_SETTINGS },
    ...TRIGGERS.map((t) => ({ ...t, kind: 'trigger' })),
  ]);
  const extra = (await held(request)).filter(
    (r) => r.kind === 'trigger' && !r.hidden && !TRIGGERS.some((t) => t.id === r.id),
  );
  if (extra.length > 0) {
    const hidden = await request.post('/api/v1/records', {
      data: {
        records: extra.map((r) => ({ id: r.id, kind: r.kind, data: r.data, hidden: true, base_change_no: r.change_no })),
      },
    });
    expect(hidden.ok(), await hidden.text()).toBe(true);
  }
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

/** Puts `target` at the top of its scroller (or `block`), so the shot shows that part. */
async function scrollTo(target: Locator, block: 'start' | 'center' | 'end' = 'start') {
  await target.evaluate((element, at) => element.scrollIntoView({ block: at, behavior: 'instant' }), block);
}

/** How many lines an element's text takes (its text's line boxes). */
function lineCount(element: Element): number {
  const range = document.createRange();
  range.selectNodeContents(element);
  return new Set([...range.getClientRects()].map((box) => Math.round(box.top))).size;
}

/** The dark theme pass: at 390 and 1280 only. */
const darkWidths = [390, 1280];

/** `description` in each theme (`src/ds/tokens/source.ts`): a switched-off picker's value. */
const DESCRIPTION = { light: 'rgb(103, 103, 103)', dark: 'rgb(154, 158, 162)' };

let ha: FakeHa;

test.beforeEach(async ({ page }) => {
  await prepare(page);
  ha = new FakeHa();
  await ha.install(page);
});

test.describe('Settings → HOME ASSISTANT', () => {
  const section = (page: Page) => page.locator('#home-assistant');
  /** REST ALARM (owner 2026-12-29): the sound, ALARM STOPS AFTER and the rest alarm on Home Assistant in one card. */
  const alarmCard = (page: Page) => page.getByRole('region', { name: copy.settings.restAlarm, exact: true });

  async function open(page: Page, status: HaStatusReply) {
    ha.set(status);
    // A second open of the same address and `#` is no new load (the browser only scrolls to the `#`), so the page would
    // keep the status it read: load it again instead, and Settings reads the new one.
    if (new URL(page.url()).pathname === '/settings') await page.reload();
    else await page.goto('/settings#home-assistant');
    await expect(section(page).getByRole('heading', { name: words.title })).toBeVisible();
  }

  const mediaBar = (page: Page) => page.getByRole('region', { name: bar.label, exact: true });

  /** A shot with the section's top in view: STATUS, URL, LOG OUT or the form, UPDATE LISTS, the env line. */
  async function topShot(page: Page, state: string) {
    await scrollTo(section(page));
    await shot(page, 'settings', state);
  }

  async function fillForm(page: Page, url = 'http://192.168.1.20:8123') {
    const form = page.getByRole('form', { name: words.loginForm });
    await form.getByRole('textbox', { name: words.url }).fill(url);
    await form.getByRole('textbox', { name: words.username }).fill('anna');
    await form.getByLabel(words.password).fill('the password');
    return form;
  }

  test('logged out: the form, logging in, wrong login, the two-factor step, wrong code', async ({ page }) => {
    await open(page, LOGGED_OUT);
    const form = page.getByRole('form', { name: words.loginForm });
    await expect(form).toBeVisible();
    // A switched-off picker's stored value reads in description, its line faint (AA).
    await expect(section(page).getByRole('combobox', { name: words.mediaPlayer })).toHaveCSS('color', DESCRIPTION.light);
    await topShot(page, 'logged-out');

    await fillForm(page);
    const wait = heldBack();
    ha.hold.login = wait.promise;
    ha.login = { status: 401, body: { error: 'wrong_login', detail: '' } };
    await form.getByRole('button', { name: words.logIn }).click();
    await expect(form.getByRole('button', { name: words.loggingIn })).toBeVisible();
    await topShot(page, 'logging-in');
    wait.release();
    ha.hold.login = undefined;
    await expect(form.getByText(words.wrongLogin)).toBeVisible();
    // LOG IN as wide as the mockup's (10rem).
    expect((await form.getByRole('button', { name: words.logIn }).boundingBox())!.width).toBeGreaterThanOrEqual(160);
    await topShot(page, 'wrong-login');

    await form.getByLabel(words.password).fill('the password');
    ha.login = { status: 200, body: { result: 'two_factor' } };
    await form.getByRole('button', { name: words.logIn }).click();
    const codeForm = page.getByRole('form', { name: words.codeForm });
    await expect(codeForm).toBeVisible();
    // The hint on one line: it has the row, not the 12rem input's width.
    const hint = codeForm.getByText(words.codeHint);
    expect((await hint.boundingBox())!.height).toBeLessThan(30);
    await topShot(page, 'two-factor');

    ha.code = { status: 401, body: { error: 'wrong_code', detail: '' } };
    await codeForm.getByRole('textbox', { name: words.code }).fill('123456');
    await codeForm.getByRole('button', { name: words.verify }).click();
    await expect(codeForm.getByText(words.wrongCode)).toBeVisible();
    await topShot(page, 'wrong-code');
  });

  test("can't reach a .local name: the line says to try its IP address", async ({ page }) => {
    await open(page, LOGGED_OUT);
    const form = await fillForm(page, 'http://homeassistant.local:8123');
    ha.login = { status: 503, body: { error: 'ha_unreachable', detail: '' } };
    await form.getByRole('button', { name: words.logIn }).click();
    await expect(form.getByText(words.cantReachLocal('homeassistant.local'))).toBeVisible();
    await topShot(page, 'cant-reach');
  });

  test('connecting', async ({ page }) => {
    await open(page, reply({ status: 'connecting' }));
    await expect(section(page).getByText(words.statuses.connecting)).toBeVisible();
    // The bar (where it shows here) says why its controls are off.
    if (await mediaBar(page).isVisible()) await expect(mediaBar(page).getByText(bar.connecting)).toBeVisible();
    await topShot(page, 'connecting');
  });

  test('a long URL wraps inside the card, at every width', async ({ page }) => {
    await open(page, reply({ status: 'unreachable', url: 'http://homeassistant-in-the-basement.example.internal:8123' }));
    await expect(section(page).getByText(words.statuses.unreachable)).toBeVisible();
    expect(await section(page).evaluate((card) => card.scrollWidth <= card.clientWidth)).toBe(true);
    await topShot(page, 'long-url');
  });

  test('connected: STATUS and the pickers, MEDIA PLAYER open', async ({ page }) => {
    await open(page, reply());
    await expect(section(page).getByText(words.statuses.connected)).toBeVisible();
    await expect(section(page).getByText(words.updateLists, { exact: true })).toBeVisible();
    await topShot(page, 'connected');
    await section(page).getByRole('combobox', { name: words.mediaPlayer }).click();
    await expect(page.getByRole('option', { name: /Bedroom speaker/ })).toBeVisible();
    if (width() >= 600) {
      // Never over its own field's label (1024 opened it upward over MEDIA PLAYER and the page title), nor over the bar.
      const list = (await page.locator('[data-part="popover"]').boundingBox())!;
      const caption = (await section(page).getByText(words.mediaPlayer, { exact: true }).boundingBox())!;
      expect(list.y >= caption.y + caption.height || list.y + list.height <= caption.y).toBe(true);
      if (await mediaBar(page).isVisible()) {
        expect(list.y + list.height).toBeLessThanOrEqual((await mediaBar(page).boundingBox())!.y);
      }
      // A popover (not the phone's sheet): inside the card. MEDIA PLAYER heads the media entities' row (owner
      // 2026-12-29), so the popover starts at its field and ends inside the card.
      const popover = (await page.locator('[data-part="popover"]').boundingBox())!;
      const field = (await section(page).getByRole('combobox', { name: words.mediaPlayer }).boundingBox())!;
      const panel = (await section(page).boundingBox())!;
      expect(popover.x).toBeGreaterThanOrEqual(panel.x);
      expect(popover.x).toBeGreaterThanOrEqual(field.x - 0.5);
      expect(popover.x + popover.width).toBeLessThanOrEqual(panel.x + panel.width + 0.5);
    }
    await expect(page.getByRole('option', { name: /Bedroom speaker/ })).toHaveCSS('border-top-style', 'solid');
    await shot(page, 'settings', 'picker');
  });

  // GLOSSARY "Media entities" (owner 2026-12-29): PLAYBACK CONTROL and VOLUME CONTROL beside MEDIA PLAYER, each Same
  // as media player while empty, their lists headed by it.
  test('the media entities: Same as media player, and its list', async ({ page }) => {
    await open(page, reply());
    const control = section(page).getByRole('combobox', { name: words.mediaControl });
    const volume = section(page).getByRole('combobox', { name: words.mediaVolume });
    const level = section(page).getByRole('combobox', { name: words.mediaVolumeLevel });
    await expect(control).toHaveText(words.sameAsPlayer);
    await expect(volume).toHaveText(words.sameAsPlayer);
    await expect(level).toHaveText(words.sameAsVolume);
    // In their order: each after the one before it, on its row or the next.
    const after = (a: { x: number; y: number }, b: { x: number; y: number }) =>
      Math.abs(a.y - b.y) < 1 ? a.x > b.x : a.y > b.y;
    const player = (await section(page).getByRole('combobox', { name: words.mediaPlayer }).boundingBox())!;
    const controlBox = (await control.boundingBox())!;
    expect(after(controlBox, player)).toBe(true);
    expect(after((await volume.boundingBox())!, controlBox)).toBe(true);
    expect(after((await level.boundingBox())!, (await volume.boundingBox())!)).toBe(true);
    await scrollTo(control);
    await control.click();
    await expect(page.getByRole('option', { name: new RegExp(words.sameAsPlayer) })).toBeVisible();
    await shot(page, 'settings', 'media-entities');
    await page.keyboard.press('Escape');
    // SCREEN: RELATIVE BRIGHTNESS, LIGHT'S STRONGEST, PRESENCE SENSOR and this browser's own dimming.
    const screenGroup = section(page).getByText(words.screen, { exact: true });
    await scrollTo(screenGroup);
    await expect(section(page).getByRole('combobox', { name: words.referenceLight })).toBeVisible();
    await expect(section(page).getByRole('checkbox', { name: words.dimWithLight })).not.toBeChecked();
    await shot(page, 'settings', 'screen-group');
  });

  test('LOG OUT asks first', async ({ page }) => {
    await open(page, reply());
    await section(page).getByRole('button', { name: words.logOut }).click();
    await expect(page.getByRole('alertdialog', { name: words.logOutTitle })).toBeVisible();
    await shot(page, 'settings', 'log-out');
  });

  test('the env login, and the env login refused', async ({ page }) => {
    await open(page, reply({ from_env: true }));
    await expect(section(page).getByText(words.logins.env)).toBeVisible();
    await topShot(page, 'env-login');
    await open(page, reply({ status: 'logged_out', from_env: true, env_error: 'wrong_login' }));
    await expect(section(page).getByText(words.envReasons.wrong_login)).toBeVisible();
    // The bar's notice takes the off trigger buttons' room: one line box.
    if (await mediaBar(page).isVisible()) {
      const notice = mediaBar(page).getByRole('link', { name: bar.envRefused });
      expect(await notice.evaluate(lineCount)).toBe(1);
    }
    await topShot(page, 'env-refused');
    await open(page, reply({ status: 'logged_out', from_env: true, env_error: 'tls_untrusted' }));
    await expect(section(page).getByText(words.envFixCertificate)).toBeVisible();
    await topShot(page, 'env-refused-certificate');
  });

  test('SWITCH USER over the env login, the web login in its place, and LOG OUT back to it', async ({ page }) => {
    await open(page, reply({ from_env: true, username: 'server', env_username: 'server' }));
    await section(page).getByRole('button', { name: words.switchUser }).click();
    const form = section(page).getByRole('form', { name: words.loginForm });
    await expect(form).toBeVisible();
    await expect(form.getByLabel(words.url)).toHaveValue('http://192.168.1.20:8123');
    await topShot(page, 'env-switch');
    await open(page, reply({ env_login: true, env_username: 'server' }));
    await expect(section(page).getByText(words.logins.web)).toBeVisible();
    await topShot(page, 'web-over-env');
    await section(page).getByRole('button', { name: words.logOut }).click();
    await expect(page.getByRole('alertdialog', { name: words.logOutToEnvTitle })).toContainText(
      words.logOutToEnvBody('server'),
    );
    await shot(page, 'settings', 'log-out-to-env');
    await open(page, reply({ status: 'logged_out', from_env: true, username: 'server', env_error: 'two_factor' }));
    await expect(section(page).getByText(words.envFixTwoFactor)).toBeVisible();
    await expect(section(page).getByRole('form', { name: words.loginForm })).toBeVisible();
    await topShot(page, 'env-two-factor');
  });

  test("TRY AGAIN when the env login can't reach Home Assistant", async ({ page }) => {
    await open(page, reply({ status: 'logged_out', from_env: true, env_error: 'ha_unreachable' }));
    const tryAgain = section(page).getByRole('button', { name: words.retryLabel });
    await expect(tryAgain).toBeVisible();
    // As wide as LOG IN (10rem), so TRYING… keeps its place.
    expect((await tryAgain.boundingBox())!.width).toBeGreaterThanOrEqual(160);
    await topShot(page, 'env-unreachable');
    const wait = heldBack();
    ha.hold.retry = wait.promise;
    await tryAgain.click();
    const busy = section(page).getByRole('button', { name: words.trying });
    await expect(busy).toHaveAttribute('aria-busy', 'true');
    await topShot(page, 'trying');
    // The server got in meanwhile: the read after the answer shows it.
    ha.set(reply({ status: 'connecting', from_env: true }));
    wait.release();
    ha.hold.retry = undefined;
    await expect(section(page).getByText(words.statuses.connecting)).toBeVisible();
    await expect(section(page).getByRole('button', { name: words.retryLabel })).toHaveCount(0);
    expect(ha.retries).toBe(1);
  });

  test('unreachable', async ({ page }) => {
    await open(page, reply({ status: 'unreachable' }));
    await expect(section(page).getByText(words.statuses.unreachable)).toBeVisible();
    await expect(alarmCard(page).getByText(words.restAlarmNotConnected)).toBeVisible();
    await expect(section(page).getByRole('button', { name: words.retryLabel })).toBeVisible();
    await topShot(page, 'unreachable');
  });

  test('the trigger buttons, and the rest alarm on Speaker', async ({ page }) => {
    await open(page, reply());
    const list = section(page).getByRole('list', { name: words.triggers });
    await expect(list.getByRole('textbox', { name: words.labelOf('Workout music') })).toHaveValue('Workout music');
    // LABEL has room for its 16 characters: "Shuffle playlist" is not cut.
    const label = list.getByRole('textbox', { name: words.labelOf('Shuffle playlist') });
    expect(await label.evaluate((input: HTMLInputElement) => input.scrollWidth <= input.clientWidth)).toBe(true);
    // From the caption: the column heads (WORKOUT MUSIC over its two columns) and the rows.
    await scrollTo(section(page).getByText(words.triggers, { exact: true }));
    await shot(page, 'settings', 'triggers');
    const card = alarmCard(page);
    const alarm = card.getByRole('radiogroup', { name: words.restAlarm });
    await scrollTo(card);
    await expect(card.getByText(words.restAlarmSpeaker(PLAYER.name))).toBeVisible();
    // ALARM SPEAKERS beside the choice: Same as media player, so the media player plays it.
    await expect(card.getByRole('combobox', { name: words.alarmSpeakers })).toHaveText(words.sameAsPlayer);
    // SEND TEST: the card's SOUND on the media player, through the server; STOP TEST while it rings.
    await card.getByRole('button', { name: words.sendTestLabel('Chime', PLAYER.name) }).click();
    await expect(card.getByText(words.testPlaying(PLAYER.name))).toBeVisible();
    expect(ha.restAlarmTests).toEqual([{ entity_ids: [PLAYER.entity_id], sound: 'chime', seconds: 3 }]);
    await shot(page, 'settings', 'rest-alarm-speaker');
    await card.getByRole('button', { name: words.stopTestLabel(PLAYER.name) }).click();
    await expect(card.getByText(words.testStopped)).toBeVisible();
    // NOTIFY: NOTIFY ACTION beside the choice (owner 2026-12-29: only this alarm uses it).
    await alarm.getByRole('radio', { name: words.restAlarms.notify }).click();
    await expect(card.getByRole('combobox', { name: words.notifyAction })).toHaveText('Phone');
    await expect(card.getByText(words.restAlarmNotify('Phone'))).toBeVisible();
    await shot(page, 'settings', 'rest-alarm-notify');
    expect(ha.restAlarmStops).toEqual([{ entity_ids: [PLAYER.entity_id] }]);
  });

  test('a new trigger button with a label and nothing to run says how to save it', async ({ page }) => {
    await open(page, reply());
    await section(page).getByRole('button', { name: words.addTrigger }).click();
    await expect(section(page).getByText(words.choosePlaceholder)).toBeVisible();
    await section(page).getByRole('textbox', { name: words.labelOf(words.newTrigger) }).fill('Fan on');
    // Named by its label once it has one.
    const label = section(page).getByRole('textbox', { name: words.labelOf('Fan on') });
    await expect(label).toHaveValue('Fan on');
    const line = section(page).getByText(words.chooseToSave);
    await expect(line).toBeVisible();
    if (width() >= 600) {
      // Every control on the row's first line; the line under them, on one line.
      const field = (await label.boundingBox())!;
      const runs = (await section(page).getByRole('combobox', { name: words.whatRuns('Fan on') }).boundingBox())!;
      const hint = (await line.boundingBox())!;
      expect(Math.abs(field.y - runs.y)).toBeLessThan(1);
      expect(hint.y).toBeGreaterThanOrEqual(field.y + field.height);
      expect(hint.height).toBeLessThan(30);
    }
    await scrollTo(line, 'center');
    await shot(page, 'settings', 'trigger-unsaved');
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
    const line = region(page).getByText(bar.notRun);
    await expect(line).toBeVisible();
    // The song keeps room for it on one line: not cut.
    expect(await line.evaluate((text) => text.scrollWidth <= text.clientWidth)).toBe(true);
    await shot(page, 'session', 'failed-tap');
    if (width() < 600) {
      // A 430 px phone has two glyphs beside the song: the line still stays inside the bar (review, Minor 5).
      await page.setViewportSize({ width: 430, height: 932 });
      await expect(region(page).locator('button[data-part="trigger"]')).toHaveCount(2);
      await expect(line).toBeVisible();
      const song = (await region(page).locator('[data-part="song"]').boundingBox())!;
      const barBox = (await region(page).boundingBox())!;
      const text = (await line.boundingBox())!;
      expect(text.y).toBeGreaterThanOrEqual(barBox.y);
      expect(text.y + text.height).toBeLessThanOrEqual(barBox.y + barBox.height);
      expect(song.y + song.height).toBeLessThanOrEqual(barBox.y + barBox.height);
      await page.screenshot({ path: join(SHOTS, '430-session-failed-tap.png') });
    }
  });

  test('a trigger tap: Sending…, then Done', async ({ page }) => {
    await open(page);
    const wait = heldBack();
    ha.hold.act = wait.promise;
    await region(page).getByRole('button', { name: 'Workout music', exact: true }).click();
    await expect(region(page).getByText(bar.sending)).toBeVisible();
    await shot(page, 'session', 'sending');
    wait.release();
    await expect(region(page).getByText(bar.done)).toBeVisible();
    await shot(page, 'session', 'done');
  });

  test('every trigger button beside the song where it fits, as its glyph where its label does not', async ({ page }) => {
    await open(page);
    const inBar = region(page).locator('button[data-part="trigger"]');
    // Owner 2026-12-29: the triggers as icons in the bar, as the board's. From 600 px all three fit (the three labels
    // need more than the desktop's room beside the song); a 390 px phone has room for one.
    const expected = width() >= 600 ? ['Shuffle playlist', 'Workout music', 'Lights down'] : ['Workout music'];
    await expect(inBar).toHaveCount(expected.length);
    const drawn = await inBar.evaluateAll((buttons) =>
      buttons.map((b) => ({ name: b.getAttribute('aria-label') ?? b.textContent, glyph: b.hasAttribute('data-glyph-only') })),
    );
    expect(drawn.map((b) => b.name)).toEqual(expected);
    // Under 900 px glyphs alone; wide, the bolts keep their labels first, so at 1280 no two glyphs look alike.
    if (width() < 900) expect(drawn.every((b) => b.glyph)).toBe(true);
    if (width() >= 1280) expect(drawn.filter((b) => b.glyph && b.name !== 'Workout music').length).toBeLessThanOrEqual(1);
    // Nothing cut: the bar never scrolls for them.
    expect(await region(page).evaluate((el) => el.scrollWidth <= el.clientWidth)).toBe(true);
    // Wide, volume is in the bar too, so nothing is left for ⋯.
    if (width() >= 900) await expect(region(page).getByRole('button', { name: bar.more })).toHaveCount(0);
    await shot(page, 'session', 'triggers');
  });

  test('More music controls open; it closes on a tap outside it and after a trigger in it runs', async ({ page }) => {
    // Wide, the three fit beside the song with volume: more than fit, so some go into ⋯.
    if (width() >= 900) await upsert(page.context().request, MANY);
    await open(page);
    const more = region(page).getByRole('button', { name: bar.more });
    const menu = page.getByRole('menu', { name: bar.more });
    await more.click();
    await expect(menu).toBeVisible();
    if (width() >= 900) {
      // Above the bar, at its end (RESPONSIVE.md "Media bar"), holding what did not fit and no volume.
      const box = (await menu.boundingBox())!;
      const barBox = (await region(page).boundingBox())!;
      // On the bar's 1 px line at most.
      expect(box.y + box.height).toBeLessThanOrEqual(barBox.y + 1.5);
      expect(box.x + box.width).toBeGreaterThan(barBox.x + barBox.width - 48);
      expect(await menu.getByRole('menuitem').count()).toBeGreaterThan(0);
      await expect(menu.getByRole('slider')).toHaveCount(0);
    }
    await shot(page, 'session', 'more');
    // A tap outside it, the bar's song too (the phone's menu covers the rest countdown).
    await region(page).getByText('Midnight City').click();
    await expect(menu).toBeHidden();
    await shot(page, 'session', 'more-closed');
    await more.click();
    if (width() >= 900) {
      // A trigger run from it closes it.
      await menu.getByRole('menuitem').last().click();
      await expect(menu).toBeHidden();
      return;
    }
    const item = menu.getByRole('menuitem', { name: 'Lights down' });
    if (width() >= 600) {
      // Every trigger button as its glyph in the bar; ⋯ holds volume alone.
      await expect(item).toHaveCount(0);
      await expect(menu.getByRole('slider', { name: bar.volume })).toBeVisible();
      return;
    }
    await item.click();
    await expect(menu).toBeHidden();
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

test.describe('the dark theme', () => {
  test.beforeEach(async ({ page }) => {
    test.skip(!darkWidths.includes(width()), 'the dark pass is drawn at 390 and 1280');
    // The app follows `prefers-color-scheme` (SbProvider).
    await page.emulateMedia({ colorScheme: 'dark' });
  });

  test('Settings connected, and unreachable with its pickers off', async ({ page }) => {
    const section = page.locator('#home-assistant');
    ha.set(reply());
    await page.goto('/settings#home-assistant');
    await expect(section.getByText(words.statuses.connected)).toBeVisible();
    await expect(page.locator('html')).toHaveAttribute('data-theme', 'dark');
    await scrollTo(section);
    await shot(page, 'settings', 'connected-dark');
    ha.set(reply({ status: 'unreachable' }));
    await page.reload();
    await expect(section.getByText(words.statuses.unreachable)).toBeVisible();
    await expect(section.getByRole('combobox', { name: words.mediaPlayer })).toHaveCSS('color', DESCRIPTION.dark);
    await scrollTo(section);
    await shot(page, 'settings', 'unreachable-dark');
  });

  test('the bar playing, and unreachable', async ({ page }) => {
    const region = page.getByRole('region', { name: bar.label, exact: true });
    await page.goto('/session');
    await expect(region.getByText('Midnight City')).toBeVisible();
    await shot(page, 'session', 'playing-dark');
    ha.set(reply({ status: 'unreachable' }));
    await expect(region.getByRole('link', { name: bar.cantReach })).toBeVisible();
    await shot(page, 'session', 'unreachable-dark');
  });
});
