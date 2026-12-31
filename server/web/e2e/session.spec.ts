/**
 * The session walk (plan 5b), after the walk and the motion spec on the same server, at both sizes: the IndexedDB store
 * against the local store suite, then logging on the web from the dashboard's bar to a corrected set, a picture upload
 * and the wake lock. It has its own account, and first puts the routines and the rotation back and hides what the specs
 * before it logged, so that Routine B is next. Every word it looks for comes from the copy table.
 *
 * Screenshots are the window only (a full page's capture lays the page out 1 px wide for a moment), dark and light.
 */
import { randomBytes } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { crc32, deflateSync } from 'node:zlib';

import {
  chromium,
  expect,
  request,
  test,
  type APIRequestContext,
  type BrowserContext,
  type Locator,
  type Page,
  type Request,
} from '@playwright/test';
import { build } from 'vite';

import type { ChangesPage, PulledRecord } from '../src/api/types';
import { copy } from '../src/app/copy';
import type { LocalStore } from '../src/model/localStore';
import { runLocalStoreSuite } from '../src/model/localStoreSuite';
import { SIZES } from './sizes';

test.describe.configure({ mode: 'serial' });

const USERNAME = 'e2e-session';
/** A throwaway, for a server that lives as long as the run (`servers.ts`). */
const PASSWORD = process.env.E2E_PASSWORD!;
const PICTURE_LIMIT = 262144;
/** LOG SET takes no tap for this long after a set (`LOG_HOLD_MS`). */
const HOLD_MS = 1100;

const words = copy.session;

let context: BrowserContext;
let page: Page;
let api: APIRequestContext;
let phone = false;
const pageErrors: string[] = [];

/**
 * The two seeded routines, what Routine B's first exercise is called, and its first one lifted with dumbbells (the walk
 * before has reordered the routine, so neither is a fixed name).
 */
let routineA: PulledRecord;
let routineB: PulledRecord;
let first = '';
let dumbbell = '';
/** The session logged here. */
let sessionId = '';

test.beforeAll(async ({ browser }, info) => {
  phone = info.project.name.startsWith('phone');
  api = await request.newContext({ baseURL: info.project.use.baseURL });
  await ownAccount(info.project.name);
  await seed();
  context = await browser.newContext(info.project.use);
  // Counts the screen wake lock's requests and how they end.
  await context.addInitScript(`(() => {
    window.__wake = { asked: 0, granted: 0, refused: 0 };
    const lock = navigator.wakeLock;
    if (!lock) return;
    const ask = lock.request.bind(lock);
    lock.request = (type) => {
      window.__wake.asked += 1;
      return ask(type).then(
        (held) => { window.__wake.granted += 1; return held; },
        (error) => { window.__wake.refused += 1; throw error; },
      );
    };
  })()`);
  const login = await context.request.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } });
  expect(login.status()).toBe(200);
  page = await context.newPage();
  page.on('pageerror', (error) => pageErrors.push(error.message));
});

// Playwright wants the fixtures' pattern, empty as it is.
// eslint-disable-next-line no-empty-pattern
test.afterEach(async ({}, info) => {
  if (info.status !== info.expectedStatus) await shot(`failed-${info.title.replaceAll(/[^a-z0-9]+/gi, '-')}`);
  expect.soft(pageErrors.splice(0), 'errors thrown in the page').toEqual([]);
});

test.afterAll(async () => {
  await api?.dispose();
  await context?.close();
});

/** This spec's account, on a server that has one already; on a new one (the spec run alone) the first account too. */
async function ownAccount(project: string) {
  const size = SIZES.find((each) => project.startsWith(each.name))!;
  const state = (await (await api.get('/api/v1/setup')).json()) as { needs_setup: boolean };
  if (state.needs_setup) {
    // The token stays out of the assertion's output.
    const made = await api.post('/api/v1/setup', {
      data: { username: 'e2e', password: PASSWORD, setup_token: process.env[size.tokenVar] },
    });
    expect(made.status()).toBe(201);
  } else {
    expect((await api.post('/api/v1/login', { data: { username: 'e2e', password: PASSWORD } })).status()).toBe(200);
  }
  const added = await api.post('/api/v1/accounts', { data: { username: USERNAME, password: PASSWORD } });
  expect([201, 409]).toContain(added.status());
  expect((await api.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } })).status()).toBe(200);
}

/** Every stored record, asked over the API's own session. */
async function records(): Promise<PulledRecord[]> {
  const all: PulledRecord[] = [];
  for (let since = 0; ; ) {
    const response = await api.get(`/api/v1/changes?since=${since}&limit=500`);
    expect(response.ok()).toBe(true);
    const reply = (await response.json()) as ChangesPage;
    all.push(...reply.records);
    if (!reply.more) return all;
    since = reply.next;
  }
}

async function byId(id: string): Promise<PulledRecord> {
  const found = (await records()).find((record) => record.id === id);
  if (found === undefined) throw new Error('the record is not stored');
  return found;
}

interface Write {
  id: string;
  kind: string;
  hidden?: boolean;
  data: unknown;
  base?: number;
}

async function write(writes: Write[]) {
  for (let at = 0; at < writes.length; at += 100) {
    const response = await api.post('/api/v1/records', {
      data: {
        records: writes
          .slice(at, at + 100)
          .map(({ id, kind, hidden = false, data, base = 0 }) => ({ id, kind, hidden, data, base_change_no: base })),
      },
    });
    expect(response.ok(), await response.text()).toBe(true);
  }
}

const again = (record: PulledRecord, change: Partial<Write> = {}): Write => ({
  id: record.id,
  kind: record.kind,
  hidden: record.hidden,
  data: record.data,
  base: record.change_no,
  ...change,
});

const newId = () => randomBytes(16).toString('hex');

const day = (atMs: number) => {
  const at = new Date(atMs);
  return [at.getFullYear(), at.getMonth() + 1, at.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
};

type Item = { exercise_id?: string };

/**
 * The routines and the rotation as seeded again, everything logged before hidden, then Routine B done 6 days ago (so
 * each of its exercises has a weight to start from) and Routine A 3 days ago: B is next.
 */
async function seed() {
  const held = await records();
  const logged = (kind: string) => held.filter((r) => r.kind === kind && !r.hidden).map((r) => again(r, { hidden: true }));
  // The sets first: a session hidden before its sets changed would count again (R22).
  await write(logged('set'));
  await write(logged('session'));

  const routines = held.filter((r) => r.kind === 'routine' && !r.hidden);
  const rotation = held.find((r) => r.kind === 'rotation')!;
  const order = rotation.data.routine_ids as string[];
  routineA = routines.find((r) => r.id === order[0])!;
  routineB = routines.find((r) => r.id === order[1])!;
  await write([
    again(routineA, { data: { ...routineA.data, name: 'Routine A' } }),
    again(routineB, { data: { ...routineB.data, name: 'Routine B' } }),
    again(rotation, { hidden: false }),
  ]);

  const items = [...(routineB.data.items as Item[]), ...(routineB.data.variants as Item[][]).flat()];
  const exerciseIds = [...new Set(items.flatMap((item) => (item.exercise_id ? [item.exercise_id] : [])))];
  const done = (routine: PulledRecord, daysAgo: number, variant: number, exercises: string[]): Write[] => {
    const atMs = Date.now() - daysAgo * 86_400_000;
    const id = newId();
    return [
      { id, kind: 'session', data: { routine_id: routine.id, variant, started_at_ms: atMs, day: day(atMs) } },
      ...exercises.map((exercise, at) => ({
        id: newId(),
        kind: 'set',
        data: {
          session_id: id,
          exercise_id: exercise,
          set_no: 1,
          weight_g: 8000 + at * 2000,
          reps: 8,
          logged_at_ms: atMs + at * 60_000,
        },
      })),
    ];
  };
  const aFirst = (routineA.data.items as Item[])[0]!.exercise_id!;
  // B's last variant was B2, so B1 is next.
  await write([...done(routineB, 6, 2, exerciseIds), ...done(routineA, 3, 1, [aFirst])]);

  const main = routineB.data.items as Item[];
  first = (await byId(main[0]!.exercise_id!)).data.name as string;
  const all = await records();
  const exercises = main.flatMap((item) => all.filter((r) => r.id === item.exercise_id));
  dumbbell = exercises.find((r) => r.data.equipment === 'dumbbell')!.data.name as string;
}

async function shot(name: string, folder?: string) {
  const { outputDir, name: project } = test.info().project;
  const size = folder ?? project.replace(/-session$/, '');
  for (const colorScheme of ['dark', 'light'] as const) {
    await page.emulateMedia({ colorScheme });
    await page.screenshot({ path: `${outputDir}/screens/${size}/session-${name}-${colorScheme}.png` });
  }
  await page.emulateMedia({ colorScheme: null });
}

/** The menu rail's range (RESPONSIVE.md "Tablet"). */
const TABLETS = [
  { width: 1024, height: 1366 },
  { width: 908, height: 1000 },
];

/** The desktop walk only: the same state at the tablet sizes, in `screens/<width>x<height>/`. */
async function tabletShots(name: string, ready: () => Promise<void>) {
  if (phone) return;
  const own = page.viewportSize()!;
  for (const size of TABLETS) {
    await page.setViewportSize(size);
    await ready();
    await shot(name, `${size.width}x${size.height}`);
  }
  await page.setViewportSize(own);
  await ready();
}

const box = async (locator: Locator) => (await locator.boundingBox())!;
const rightEdge = async (locator: Locator) => {
  const { x, width } = await box(locator);
  return x + width;
};
const column = () => page.locator('main [data-part="column"]').first();

const heading = (name: string | RegExp) => page.getByRole('heading', { level: 1, name, exact: true });
const button = (name: string) => page.getByRole('button', { name, exact: true });
const link = (name: string | RegExp) => page.getByRole('link', { name, exact: true });
const spin = (name: string) => page.getByRole('spinbutton', { name, exact: true });
const navLink = (name: string) =>
  page.getByRole('navigation', { name: copy.nav.main }).getByRole('link', { name, exact: true });
const nextBar = () => page.getByRole('region', { name: copy.dashboard.next, exact: true }).getByRole('link');
/** The exercise's row in the session's list. */
const row = (name: string, done: number, shown = true) => button(words.rowLabel(name, null, done, 3, shown));
const timer = () => page.getByRole('timer');
const wake = () => page.evaluate<{ asked: number; granted: number; refused: number }>('window.__wake');

/** The dashboard's counts and map are in (the server's stats come after the page). */
const dashboardDrawn = () => expect(page.locator('[data-component="SbHeatMap"] [data-state]').first()).toBeVisible();

async function home() {
  await navLink(phone ? copy.nav.home : copy.nav.dashboard).click();
  await expect(heading(copy.dashboard.title)).toBeVisible();
}

/** Back from the session page: its own link below 900 px, the side menu wide. */
async function leaveSession() {
  if (phone) await link(words.homeLabelNotStarted).click();
  else await navLink(copy.nav.dashboard).click();
  await expect(heading(copy.dashboard.title)).toBeVisible();
}

/** The session's records as stored: it, and its sets in the order they were logged. */
async function storedSession() {
  const all = await records();
  const session = all.find((r) => r.id === sessionId)!;
  const sets = all
    .filter((r) => r.kind === 'set' && r.data.session_id === sessionId)
    .sort((a, b) => (a.data.logged_at_ms as number) - (b.data.logged_at_ms as number));
  return { session, sets };
}

const shownSets = async () => (await storedSession()).sets.filter((set) => !set.hidden);

test.describe('the IndexedDB store passes the local store suite in Chromium', () => {
  let store: Page;
  let stores = 0;

  test.beforeAll(async () => {
    // The store's own code, as the app builds it, bundled alone: the production build holds no test hook.
    const built = await build({
      configFile: false,
      logLevel: 'silent',
      build: {
        write: false,
        minify: false,
        lib: {
          entry: fileURLToPath(new URL('../src/model/localStore.ts', import.meta.url)),
          formats: ['iife'],
          name: 'localStore',
          fileName: 'localStore',
        },
      },
    });
    const [output] = Array.isArray(built) ? built : [built];
    const code = (output as { output: { code: string }[] }).output[0]!.code;
    store = await context.newPage();
    store.on('pageerror', (error) => pageErrors.push(error.message));
    // Any page of the server's origin: the app's own would open its store beside these.
    await store.goto('/api/v1/health');
    await store.addScriptTag({ content: `${code}\nwindow.localStore = localStore; window.stores = [];` });
  });

  test.afterAll(async () => {
    await store?.close();
  });

  /** A new, empty `openIdbStore` in the page, each of its calls run there. */
  async function make(): Promise<LocalStore> {
    const name = `suite-${Date.now()}-${(stores += 1)}`;
    const { at, durable } = await store.evaluate<{ at: number; durable: boolean }, string>(async (database) => {
      const own = globalThis as unknown as {
        localStore: { openIdbStore(name: string): Promise<{ durable: boolean }> };
        stores: unknown[];
      };
      const opened = await own.localStore.openIdbStore(database);
      return { at: own.stores.push(opened) - 1, durable: opened.durable };
    }, name);
    const call = (method: string) => (...args: unknown[]) =>
      store.evaluate(
        ([index, key, values]) => {
          const own = globalThis as unknown as { stores: Record<string, (...all: unknown[]) => unknown>[] };
          return own.stores[index]![key]!(...values);
        },
        [at, method, args] as const,
      );
    const methods = [
      'loadReplica',
      'savePage',
      'clearReplica',
      'outbox',
      'putPending',
      'mergePending',
      'removePending',
      'confirmed',
      'refuse',
      'refused',
    ];
    return {
      durable,
      ...Object.fromEntries(methods.map((method) => [method, call(method)])),
    } as unknown as LocalStore;
  }

  runLocalStoreSuite(make, { test: (name, body) => test(name, body), expect });
});

test("the dashboard's bar opens Routine B not started", async () => {
  await page.goto('/');
  await expect(heading(copy.dashboard.title)).toBeVisible();
  await expect(nextBar()).toContainText('Routine B');
  await expect(nextBar()).toContainText('B1');
  await dashboardDrawn();
  await shot('dashboard-next');
  const chevron = button(copy.dashboard.otherRoutine.label);
  // A phone's bar runs to the screen's edges, as its line does.
  if (!phone) {
    const edge = await rightEdge(column());
    expect(await rightEdge(chevron), 'OTHER ROUTINE leaves the column').toBeLessThanOrEqual(edge + 0.5);
  }

  await nextBar().click();
  await expect(page).toHaveURL(new RegExp(`/session\\?routine=${routineB.id}&variant=1$`));
  await expect(heading('Routine B')).toBeVisible();
  await expect(page.getByText(words.notStarted, { exact: true })).toBeVisible();
  await expect(button(words.logSet(1))).toBeVisible();
  await expect(row(first, 0)).toBeVisible();
  await shot('start');
  await tabletShots('start', () => expect(button(words.logSet(1))).toBeInViewport({ ratio: 1 }));
  // Looking at it starts nothing.
  expect((await records()).filter((r) => r.kind === 'session' && !r.hidden)).toHaveLength(2);

  await button(words.howTo.open(first)).click();
  await expect(page.getByRole('dialog', { name: words.howTo.label(first) })).toBeVisible();
  await shot('how-to');
  await page.keyboard.press('Escape');
  await expect(page.getByRole('dialog')).toHaveCount(0);

  await page.getByRole('radio', { name: 'B2', exact: true }).check();
  await expect(page).toHaveURL(/variant=2$/);
  await shot('variant');
  await leaveSession();
});

test('OTHER ROUTINE opens Routine A', async () => {
  // It is offered only while no session runs, so it comes before the first set.
  const other = copy.dashboard.otherRoutine;
  await dashboardDrawn();
  await button(other.label).click();
  const layer = page.getByRole('dialog', { name: other.label });
  await expect(layer).toBeVisible();
  await shot('other-routine');
  await layer.getByRole('link', { name: other.row('Routine A', 'A2'), exact: true }).click();
  await expect(page).toHaveURL(new RegExp(`/session\\?routine=${routineA.id}&variant=2$`));
  await expect(heading('Routine A')).toBeVisible();
  await expect(page.getByText(words.notStarted, { exact: true })).toBeVisible();
  await leaveSession();
});

test('two sets logged, the rest counts down, +1 MIN adds a minute', async () => {
  await nextBar().click();
  await expect(heading('Routine B')).toBeVisible();
  await button(words.logSet(1)).click();
  await expect(page.getByText(words.inProgress, { exact: true }).first()).toBeVisible();
  await expect(row(first, 1)).toBeVisible();
  await page.waitForTimeout(HOLD_MS);
  await button(words.logSet(2)).click();
  await expect(row(first, 2)).toBeVisible();
  await expect(button(words.logSet(3))).toBeVisible();

  await expect(timer()).toBeVisible();
  const seconds = async () => {
    const [minutes, rest] = (await timer().innerText()).match(/\d+:\d{2}/)![0].split(':').map(Number);
    return minutes! * 60 + rest!;
  };
  const started = await seconds();
  expect(started).toBeGreaterThan(80);
  await expect.poll(seconds).toBeLessThan(started);

  await expect.poll(async () => (await records()).filter((r) => r.kind === 'session' && !r.hidden).length).toBe(3);
  sessionId = (await records())
    .filter((r) => r.kind === 'session' && !r.hidden)
    .sort((a, b) => (b.data.started_at_ms as number) - (a.data.started_at_ms as number))[0]!.id;
  await expect.poll(async () => (await shownSets()).map((set) => set.data.set_no)).toEqual([1, 2]);
  const { session, sets } = await storedSession();
  expect(session.data).toMatchObject({ routine_id: routineB.id, variant: 1 });
  const before = sets[1]!.data.logged_at_ms as number;
  await shot('rest');
  await tabletShots('rest', () => expect(timer()).toBeInViewport({ ratio: 1 }));

  await button(words.addMinuteLabel(3)).click();
  // GLOSSARY "Rest change": its own record; the session is not written.
  await expect
    .poll(async () => (await records()).filter((r) => r.kind === 'rest_change').map((r) => r.data))
    .toEqual([{ session_id: sessionId, set_id: sets[1]!.id, add_ms: 60_000 }]);
  expect((await storedSession()).session.data.rest).toBeUndefined();
  await expect.poll(seconds).toBeGreaterThan(started);
  expect(before).toBeGreaterThan(0);

  // Over, as another browser's writes would make it: the rest change hidden and the exercise's rest in the routine
  // set to 1 s, so the rest ended a second after set 2 (a rest of 0 is none: no countdown). The routine is put back
  // after.
  const change = (await records()).find((r) => r.kind === 'rest_change')!;
  const routine = await byId(routineB.id);
  type Item = Record<string, unknown>;
  const noRest = (items: unknown) =>
    (items as Item[]).map((item) => (item.exercise_id === sets[1]!.data.exercise_id ? { ...item, rest_s: 1 } : item));
  const data = routine.data as { items: Item[]; variants?: Item[][] };
  await write([
    again(change, { hidden: true }),
    again(routine, { data: { ...data, items: noRest(data.items), variants: (data.variants ?? []).map(noRest) } }),
  ]);
  try {
    await page.reload();
    await expect(timer()).toContainText('+0:');
    await shot('over');
  } finally {
    // Put back even when a step above fails: the later tests read routine B.
    await write([again(await byId(routineB.id), { data: routine.data })]);
  }
});

test('UNDO SET 2 hides it', async () => {
  const [, two] = await shownSets();
  await button(words.moreForSet).click();
  const detail = words.setDetail(String((two!.data.weight_g as number) / 1000), two!.data.reps as number);
  const undo = page.getByRole('menuitem', { name: words.undoSetLabel(2, detail), exact: true });
  await expect(undo).toBeVisible();
  await shot('menu');
  const covered = async () => {
    const menu = page.getByRole('menu');
    await expect
      .poll(async () => (await box(menu)).y, 'the menu cuts the countdown')
      .toBeLessThanOrEqual((await box(timer())).y + 0.5);
    const top = (await box(menu)).y;
    const reps = await box(page.locator('[data-component="SbStepper"]').filter({ has: spin(words.reps) }));
    expect(top > reps.y + 0.5 && top < reps.y + reps.height - 0.5, 'the menu cuts REPS').toBe(false);
  };
  await covered();
  await tabletShots('menu', covered);
  await undo.click();
  await expect(row(first, 1)).toBeVisible();
  await expect(button(words.logSet(2))).toBeVisible();
  await expect.poll(async () => (await byId(two!.id)).hidden).toBe(true);
  expect((await shownSets()).map((set) => set.data.set_no)).toEqual([1]);
});

test('the tap that turns the rest alarm on also does what it hit (F01)', async () => {
  // A rest that runs: the reloaded page has no sound yet, so it asks for a tap.
  const [one] = await shownSets();
  const stored = (await storedSession()).session;
  const rest = { set_id: one!.id, ends_at_ms: Date.now() + 90_000 };
  await write([again(stored, { data: { ...stored.data, rest } })]);
  await page.reload();
  await expect(timer()).toBeVisible();
  const hint = page.getByText(words.tapForAlarm, { exact: true });
  await expect(hint).toBeVisible();
  const reps = spin(words.reps);
  const before = Number(await reps.getAttribute('aria-valuenow'));
  const fewer = button(words.fewerReps);
  // A finger on a phone, the mouse wide: the first tap on − counts.
  if (phone) await fewer.tap();
  else await fewer.click();
  await expect(reps).toHaveAttribute('aria-valuenow', String(before - 1));
  await expect(hint).toBeHidden();
  if (phone) await button(words.moreReps).tap();
  else await button(words.moreReps).click();
  await expect(reps).toHaveAttribute('aria-valuenow', String(before));
});

test('wide at 1280 × 800, beside a routine of twelve exercises, LOG SET stays in view, scrolled or not (UX review #5)', async () => {
  test.skip(phone, 'the wide layout');
  // A routine of its own, not started, so the session under way is left alone; hidden again at the end.
  const exercises = (await records()).filter((r) => r.kind === 'exercise' && !r.hidden).slice(0, 12);
  expect(exercises).toHaveLength(12);
  const item = (routineB.data.items as Item[]).find((each) => each.exercise_id)!;
  const id = newId();
  const data = {
    ...routineB.data,
    name: 'Routine Long',
    items: exercises.map((exercise) => ({ ...item, exercise_id: exercise.id })),
    variants: [],
  };
  await write([{ id, kind: 'routine', data }]);
  const own = page.viewportSize()!;
  await page.setViewportSize({ width: 1280, height: 800 });
  try {
    await page.goto(`/session?routine=${id}`);
    await expect(heading('Routine Long')).toBeVisible();
    const list = page.locator('[data-layout="columns"] > *').first();
    const { y, height } = await box(list);
    expect(y + height, 'the list is taller than the window').toBeGreaterThan(800);
    const log = button(words.logSet(1));
    await expect(log).toBeInViewport({ ratio: 1 });
    await list.evaluate((element) => {
      const scroller = element.closest('[data-component="SbScroll"]')!;
      scroller.scrollTop = scroller.scrollHeight;
    });
    await expect(log).toBeInViewport({ ratio: 1 });
    await shot('long-routine');
  } finally {
    await page.setViewportSize(own);
    await write([again(await byId(id), { hidden: true })]);
  }
});

test('the pill leads back to the session from Stats', async () => {
  await navLink(copy.nav.stats).click();
  await expect(heading(copy.stats.title)).toBeVisible();
  const pill = link(copy.sessionPill('Routine B', 'B1'));
  await expect(pill).toBeInViewport({ ratio: 1 });
  await expect(page.locator('[data-component="SbPointChart"]').first()).toBeVisible();
  await shot('pill-stats');
  await pill.click();
  await expect(heading('Routine B')).toBeVisible();
  await expect(page.getByText(words.inProgress, { exact: true }).first()).toBeVisible();

  await home();
  const running = page.getByRole('region', { name: copy.dashboard.inProgress, exact: true });
  await expect(running.getByText(copy.dashboard.setsLogged(1), { exact: true })).toBeVisible();
  await expect(button(copy.dashboard.otherRoutine.label)).toHaveCount(0);
  await dashboardDrawn();
  await shot('dashboard-running');
  await running.getByRole('link').click();
  await expect(heading('Routine B')).toBeVisible();

  // A dumbbell's weight opens its load.
  // It is the shown row when the walk's reorder put it first.
  const anyState = [false, true].flatMap((shown) =>
    [0, 1, 2, 3].map((done) => words.rowLabel(dumbbell, null, done, 3, shown)),
  );
  await page.getByRole('button', { name: new RegExp(`^(${anyState.join('|')})$`) }).click();
  // Its words up to the weight, whatever that is.
  const [load] = words.dumbbell.open('|').split('|');
  await page.getByRole('button', { name: new RegExp(`^${(load ?? '').replaceAll(/[.*+?^${}()|[\]\\]/g, '\\$&')}`) }).click();
  await expect(page.getByRole('dialog', { name: words.dumbbell.label })).toBeVisible();
  await shot('dumbbell');
  await page.keyboard.press('Escape');
  await expect(page.getByRole('dialog')).toHaveCount(0);
});

/** A write of the web outbox. */
const isSend = (request: Request) => request.method() === 'POST' && request.url().endsWith('/api/v1/records');

/** Runs `body` with a trace of the context, kept in the test's output folder only if it fails. */
async function traced(body: () => Promise<void>) {
  await context.tracing.start({ screenshots: true, snapshots: true });
  let passed = false;
  try {
    await body();
    passed = true;
  } finally {
    await context.tracing.stop(passed ? {} : { path: test.info().outputPath('trace.zip') });
  }
}

test('a set logged offline survives a reload and is sent once', () =>
  traced(async () => {
    // The worker keeps the app from the third load: two more online loads fill its cache.
    await page.evaluate('navigator.serviceWorker.ready');
    for (let load = 0; load < 2; load += 1) {
      await page.reload();
      await expect(row(first, 1)).toBeVisible();
      await page.waitForLoadState('networkidle');
    }

    // Nothing under the finger moves when the banner comes (the UX review of wave A, as F01): REPS and LOG SET stay.
    const repsBox = () => box(page.locator('[data-component="SbStepper"]').filter({ has: spin(words.reps) }));
    const repsBefore = await repsBox();
    const logBefore = await box(button(words.logSet(2)));

    // No signal. The API is refused by a route too: the emulation alone let a send out right after a reload, once.
    await context.setOffline(true);
    let reloaded = false;
    const refused: { send: boolean; reloaded: boolean }[] = [];
    await context.route('**/api/**', (route) => {
      refused.push({ send: isSend(route.request()), reloaded });
      return route.abort('internetdisconnected');
    });
    // The stream tried again finds no server: the banner comes by itself.
    await page.evaluate(() => window.dispatchEvent(new Event('online')));
    await expect(page.getByRole('alert')).toHaveText(copy.banner.offline);
    expect(Math.abs((await repsBox()).y - repsBefore.y), 'REPS moved when the banner came').toBeLessThanOrEqual(0.5);
    const logAfter = await box(button(words.logSet(2)));
    expect(Math.abs(logAfter.y - logBefore.y), 'LOG SET moved when the banner came').toBeLessThanOrEqual(0.5);

    let sent = 0;
    context.on('response', (response) => {
      if (isSend(response.request()) && response.ok()) sent += 1;
    });
    await button(words.logSet(2)).click();
    await expect(row(first, 2)).toBeVisible();
    await expect(page.getByRole('alert')).toHaveText(copy.banner.waiting(1));
    await shot('waiting');
    const retry = button(copy.banner.retry);
    const inColumn = async () => {
      const edge = await rightEdge(column());
      expect(await rightEdge(retry), 'RETRY leaves the column').toBeLessThanOrEqual(edge + 0.5);
    };
    if (!phone) await inColumn();
    await tabletShots('waiting', inColumn);

    // No server for the worker either (the emulation reaches it), so the page comes from its cache.
    // (`fromServiceWorker` alone does not say that: it is true of a network answer the worker passed on too.)
    reloaded = true;
    const reply = await page.reload();
    expect(reply?.fromServiceWorker()).toBe(true);
    await expect(heading('Routine B')).toBeVisible();
    await expect(row(first, 2)).toBeVisible();
    await expect(button(words.logSet(3))).toBeVisible();
    await expect(page.getByRole('alert')).toHaveText(copy.banner.waiting(1));
    // The reopened app tried to send, and the route stopped it.
    await expect.poll(() => refused.some((each) => each.send && each.reloaded), 'a send after the reload').toBe(true);
    expect((await shownSets()).map((set) => set.data.set_no), 'nothing reached the server').toEqual([1]);
    expect(sent).toBe(0);

    // The route first: the `online` event sends at once.
    await context.unroute('**/api/**');
    await context.setOffline(false);
    await expect(page.getByRole('alert')).toHaveCount(0);
    await expect.poll(async () => (await shownSets()).map((set) => set.data.set_no)).toEqual([1, 2]);
    await expect.poll(() => sent).toBe(1);
    // One undone, the first, and this one: nothing was stored twice.
    await page.reload();
    await expect(row(first, 2)).toBeVisible();
    expect((await storedSession()).sets).toHaveLength(3);
    expect(sent, 'sent once').toBe(1);
  }));

test('a set is corrected on the session detail page', async () => {
  const [, two] = await shownSets();
  const kg = (two!.data.weight_g as number) / 1000;
  // Which exercise comes first depends on what the walk left (Shoulder press after the full run, a dumbbell one): a
  // dumbbell's weight reads per dumbbell (walk F14).
  const dumbbell = (await byId(two!.data.exercise_id as string)).data.equipment === 'dumbbell';
  const detailOf = (weight: number) =>
    dumbbell
      ? copy.sessionDetail.setDetailEach(String(weight), two!.data.reps as number)
      : words.setDetail(String(weight), two!.data.reps as number);
  const weightLabel = dumbbell ? copy.sessionDetail.weightEach : words.weight;
  const value = detailOf(kg);

  await navLink(copy.nav.stats).click();
  await page.locator(`a[href="/sessions/${sessionId}"]`).click();
  await expect(page).toHaveURL(new RegExp(`/sessions/${sessionId}$`));
  await shot('detail');
  // The words of every HIDE and UNHIDE end on one edge: the text's own, the buttons' boxes line up either way.
  // Measured here: below 900 px the editor takes the list's place.
  const rowActions = page.locator('main li > [data-component="SbButton"]');
  await expect(rowActions.first()).toBeVisible();
  const actions = await rowActions.evaluateAll((buttons) =>
    buttons.map((each) => {
      const range = document.createRange();
      const text = document.createTreeWalker(each, NodeFilter.SHOW_TEXT).nextNode()!;
      range.selectNodeContents(text);
      return { word: text.textContent!, right: range.getBoundingClientRect().right };
    }),
  );
  expect(actions.map((each) => each.word)).toEqual(expect.arrayContaining([copy.stats.hide, copy.stats.unhide]));
  expect(new Set(actions.map((each) => Math.round(each.right))).size, 'HIDE and UNHIDE end apart').toBe(1);
  await button(copy.sessionDetail.correct(2, first, value)).click();
  await expect(spin(weightLabel)).toBeVisible();
  if (!phone) {
    // Walk F20: the selected row's fade is drawn across the whole row, HIDE included.
    const selected = button(copy.sessionDetail.correct(2, first, value));
    const row = selected.locator('xpath=ancestor::li[1]');
    const drawn = await row.evaluate((li) => ({
      fade: getComputedStyle(li).backgroundImage,
      to: li.getBoundingClientRect().right,
      hideTo: li.querySelector('[data-component="SbButton"]')!.getBoundingClientRect().right,
    }));
    expect(drawn.fade).toContain('gradient');
    expect(drawn.to).toBeGreaterThanOrEqual(drawn.hideTo);
    // The row a keyboard just chose shows the accent focus ring, as every other control.
    // From the keyboard: to its HIDE and back.
    await selected.focus();
    await page.keyboard.press('Tab');
    await page.keyboard.press('Shift+Tab');
    await expect(selected).toBeFocused();
    expect(await selected.evaluate((b) => getComputedStyle(b).outlineStyle)).toBe('solid');
    expect(await selected.evaluate((b) => getComputedStyle(b).outlineWidth)).toBe('2px');
  }
  await button(words.raiseWeight).click();
  await expect(page.getByText(copy.unsaved, { exact: true }).first()).toBeVisible();
  await shot('detail-edit');
  await tabletShots('detail-edit', () => expect(button(copy.save)).toBeInViewport({ ratio: 1 }));
  await button(copy.save).click();

  await expect.poll(async () => (await byId(two!.id)).hidden).toBe(true);
  await expect.poll(async () => (await shownSets()).map((set) => set.data.corrects)).toEqual([undefined, two!.id]);
  const corrected = (await shownSets())[1]!;
  expect(corrected.data).toMatchObject({ set_no: 2, weight_g: kg * 1000 + 250, logged_at_ms: two!.data.logged_at_ms });
  expect((await byId(two!.id)).data).toEqual(two!.data);
  // Below 900 px the editor stays on the new set, as a sub-view: back returns to the list.
  if (phone) await page.goBack();
  await expect(
    button(copy.sessionDetail.correct(2, first, detailOf(kg + 0.25))),
  ).toBeVisible();
});

/** A 600 × 400 PNG of four colour blocks, made here: nothing is downloaded. */
function png(width: number, height: number): Buffer {
  const chunk = (type: string, data: Buffer) => {
    const body = Buffer.concat([Buffer.from(type), data]);
    const out = Buffer.alloc(body.length + 8);
    out.writeUInt32BE(data.length, 0);
    body.copy(out, 4);
    out.writeUInt32BE(crc32(body), out.length - 4);
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0);
  header.writeUInt32BE(height, 4);
  // 8 bits a channel, RGB.
  header.set([8, 2], 8);
  const lines = Buffer.alloc(height * (1 + width * 3));
  for (let y = 0; y < height; y += 1) {
    for (let x = 0; x < width; x += 1) {
      const colour = [x < width / 2 ? 220 : 40, y < height / 2 ? 160 : 60, (x + y) % 256];
      lines.set(colour, y * (1 + width * 3) + 1 + x * 3);
    }
  }
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', header),
    chunk('IDAT', deflateSync(lines)),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

test('a picture is chosen and saved', async () => {
  const id = (routineB.data.items as Item[])[0]!.exercise_id!;
  await page.goto(`/exercises/${id}`);
  const choose = button(copy.exercises.choosePicture);
  await choose.scrollIntoViewIfNeeded();
  const chooser = page.waitForEvent('filechooser');
  await choose.click();
  await (await chooser).setFiles({ name: 'picture.png', mimeType: 'image/png', buffer: png(600, 400) });
  await expect(page.getByText(copy.exercises.pictureNew, { exact: true })).toBeVisible();
  await button(copy.exercises.useBuiltIn).or(button(copy.exercises.removePicture)).scrollIntoViewIfNeeded();
  await shot('picture-new');
  await button(copy.exercises.saveLabel(first)).click();

  await expect.poll(async () => (await byId(id)).data.picture_upload ?? null).not.toBeNull();
  const upload = (await byId(id)).data.picture_upload as string;
  const picture = await api.get(`/api/v1/pictures/${upload}`);
  expect(picture.status()).toBe(200);
  expect(picture.headers()['content-type']).toBe('image/jpeg');
  const bytes = await picture.body();
  expect([...bytes.subarray(0, 3)]).toEqual([0xff, 0xd8, 0xff]);
  expect(bytes.length).toBeLessThanOrEqual(PICTURE_LIMIT);
  await expect(page.getByText(copy.exercises.pictureUploaded, { exact: true })).toBeVisible();
  await shot('picture-saved');
});

test('the wake lock request throws nothing', async () => {
  await page.goto('/session');
  await expect(heading('Routine B')).toBeVisible();
  // Asked, and answered one way or the other: Chromium may grant it or not.
  await expect.poll(async () => (await wake()).asked).toBeGreaterThan(0);
  await expect.poll(async () => {
    const { asked, granted, refused } = await wake();
    return granted + refused === asked;
  }).toBe(true);
  expect(pageErrors).toEqual([]);
});

// Plain HTTP, the owner's normal case (owner 2026-12-30): a name Chromium resolves to this server is not a secure
// context, as the phone's LAN address is not.
// eslint-disable-next-line no-empty-pattern
test('over plain HTTP: a typed REPS is logged, a reload asks first while a set waits (F02, F03)', async ({}, info) => {
  const port = new URL(info.project.use.baseURL!).port;
  const insecure = await chromium.launch({ args: ['--host-resolver-rules=MAP sibyl.test 127.0.0.1'] });
  try {
    const own = await insecure.newContext({ ...info.project.use, baseURL: `http://sibyl.test:${port}` });
    const http = await own.newPage();
    const errors: string[] = [];
    http.on('pageerror', (error) => errors.push(error.message));
    // Logged in from the page: the name resolves in the browser only.
    await http.goto('/api/v1/health');
    const login = await http.evaluate(
      (body) =>
        fetch('/api/v1/login', { method: 'POST', headers: { 'content-type': 'application/json' }, body }).then(
          (reply) => reply.status,
        ),
      JSON.stringify({ username: USERNAME, password: PASSWORD }),
    );
    expect(login).toBe(200);
    await http.goto('/session');
    expect(await http.evaluate(() => window.isSecureContext)).toBe(false);
    await expect(http.getByRole('heading', { level: 1, name: 'Routine B', exact: true })).toBeVisible();

    // A tap on REPS types a number (the phone's number keyboard).
    const reps = http.getByRole('spinbutton', { name: words.reps, exact: true });
    if (phone) await reps.tap();
    else await reps.click();
    const field = http.getByRole('textbox', { name: words.reps, exact: true });
    await expect(field).toBeFocused();
    await expect(field).toHaveAttribute('inputmode', 'numeric');
    await field.fill('6');
    await field.press('Enter');
    await expect(reps).toHaveAttribute('aria-valuenow', '6');


    // The server gone for this page: the set waits, the banner says to keep the page open, a close asks first.
    await own.route('**/api/**', (route) => route.abort('connectionrefused'));
    const before = (await shownSets()).length;
    const log = http.getByRole('button', { name: new RegExp(`^${words.logSet(99).replace('99', '\\d+')}$`) });
    await log.click();
    await expect(http.getByText(copy.banner.waitingKeepOpen(1), { exact: true })).toBeVisible();
    // On the dashboard, a page shorter than the window, the banner stands at the window's foot as elsewhere (#6).
    if (phone) await http.getByRole('link', { name: words.homeLabel, exact: true }).click();
    else await http.getByRole('navigation', { name: copy.nav.main }).getByRole('link', { name: copy.nav.dashboard, exact: true }).click();
    await expect(http.getByRole('heading', { level: 1, name: copy.dashboard.title, exact: true })).toBeVisible();
    const gap = await http.locator('[data-placement="foot"]').evaluate((banner) => {
      const scroller = banner.parentElement!.parentElement!;
      return scroller.getBoundingClientRect().bottom - banner.getBoundingClientRect().bottom;
    });
    expect(Math.abs(gap), 'the banner is at the foot').toBeLessThanOrEqual(1);
    const asked = new Promise<string>((resolve) =>
      http.once('dialog', (dialog) => {
        resolve(dialog.type());
        void dialog.dismiss();
      }),
    );
    await http.close({ runBeforeUnload: true });
    expect(await asked).toBe('beforeunload');
    expect(http.isClosed()).toBe(false);

    // Back: sent within moments (the 2 s probe), the banner gone, the set stored once.
    await own.unroute('**/api/**');
    await expect(http.getByText(copy.banner.waitingKeepOpen(1), { exact: true })).toBeHidden({ timeout: 8_000 });
    await expect.poll(async () => (await shownSets()).length).toBe(before + 1);
    expect((await shownSets()).at(-1)!.data.reps).toBe(6);
    // Nothing waits: closing asks nothing.
    await http.close({ runBeforeUnload: true });
    await expect.poll(() => http.isClosed()).toBe(true);
    expect(errors).toEqual([]);
    await own.close();
  } finally {
    await insecure.close();
  }
});

// The owner's case (spec "Devices"): two pages on one account follow each other through the server's `live` messages,
// with no reload and no pull of their own.
test('two pages follow each other: a set in one moves the other, and +1 MIN in both adds two minutes', async ({
  browser,
}, info) => {
  await seed();
  const href = `/session?routine=${routineB.id}&variant=1`;
  const open = async () => {
    const own = await browser.newContext(info.project.use);
    const login = await own.request.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } });
    expect(login.status()).toBe(200);
    const shown = await own.newPage();
    await shown.goto(href);
    await expect(shown.getByRole('heading', { level: 1, name: 'Routine B', exact: true })).toBeVisible();
    return { own, shown };
  };
  const a = await open();
  const b = await open();
  try {
    const second = (await byId((routineB.data.items as Item[])[1]!.exercise_id!)).data.name as string;
    const selected = (p: Page) => p.getByRole('button', { name: /, shown$/ });
    const left = async (p: Page) => {
      const [minutes, seconds] = (await p.getByRole('timer').innerText()).match(/\d+:\d{2}/)![0].split(':').map(Number);
      return minutes! * 60 + seconds!;
    };
    const quick = { timeout: 2_000 };

    // A logs a set of the second exercise; B shows its rest and moves to it, without a tap.
    await a.shown.getByRole('button', { name: new RegExp(`^${second},`) }).click();
    await a.shown.getByRole('button', { name: words.logSet(1), exact: true }).click();
    await expect(b.shown.getByRole('timer')).toBeVisible(quick);
    await expect(selected(b.shown)).toHaveAccessibleName(new RegExp(`^${second},`), quick);
    await expect.poll(async () => Math.abs((await left(a.shown)) - (await left(b.shown))), quick).toBeLessThanOrEqual(1);

    // +1 MIN in both: both count, on both pages.
    const before = await left(a.shown);
    await a.shown.getByRole('button', { name: words.addMinuteLabel(2), exact: true }).click();
    await b.shown.getByRole('button', { name: words.addMinuteLabel(2), exact: true }).click();
    for (const p of [a.shown, b.shown]) {
      await expect.poll(() => left(p), quick).toBeGreaterThanOrEqual(before + 120 - 5);
    }
  } finally {
    await a.own.close();
    await b.own.close();
  }
});
