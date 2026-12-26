/**
 * The walk, in order, on one tab: FIRST ACCOUNT, every page, one save on each page that writes (checked through the
 * API and after a reload), LOG OUT, a wrong password, LOG IN, and a session that the server has ended. Every word it
 * looks for comes from the copy table.
 */
import { randomBytes } from 'node:crypto';

import { expect, request, test, type APIRequestContext, type Locator, type Page } from '@playwright/test';

import type { ChangesPage, PulledRecord } from '../src/api/types';
import { copy } from '../src/app/copy';
import { formatKg } from '../src/model/kg';
import { SIZES } from './sizes';

test.describe.configure({ mode: 'serial' });

const USERNAME = 'e2e';
/** A throwaway, for a server that lives as long as the run (`servers.ts`); the motion spec logs in with it too. */
const PASSWORD = process.env.E2E_PASSWORD!;

let page: Page;
let api: APIRequestContext;
let phone = false;
const pageErrors: string[] = [];

test.beforeAll(async ({ browser }, info) => {
  phone = info.project.name === 'phone';
  const context = await browser.newContext(info.project.use);
  page = await context.newPage();
  page.on('pageerror', (error) => pageErrors.push(error.message));
  api = await request.newContext({ baseURL: info.project.use.baseURL });
});

// Playwright wants the fixtures' pattern, empty as it is.
// eslint-disable-next-line no-empty-pattern
test.afterEach(async ({}, info) => {
  if (info.status !== info.expectedStatus) await shot(`failed-${info.title.replaceAll(/[^a-z0-9]+/gi, '-')}`);
  expect.soft(pageErrors.splice(0), 'errors thrown in the page').toEqual([]);
});

test.afterAll(async () => {
  await api?.dispose();
  await page?.context().close();
});

/**
 * Kept after the run, unlike a test's own output folder: `test-results/screens/<size>/`. Only the window with
 * `fullPage: false`: a full page's capture lays the page out 1 px wide for a moment, which swaps it to the phone
 * layout and ends a drag.
 */
async function shot(name: string, { fullPage = true } = {}) {
  const { outputDir, name: size } = test.info().project;
  await page.screenshot({ path: `${outputDir}/screens/${size}/${name}.png`, fullPage });
}

const heading = (name: string, level = 1) => page.getByRole('heading', { level, name, exact: true });
const button = (name: string) => page.getByRole('button', { name, exact: true });
const field = (name: string) => page.getByRole('textbox', { name, exact: true });
const spin = (name: string) => page.getByRole('spinbutton', { name, exact: true });
const navLink = (name: string) =>
  page.getByRole('navigation', { name: copy.nav.main }).getByRole('link', { name, exact: true });

type NavPage = 'dashboard' | 'stats' | 'routines' | 'exercises' | 'equipment' | 'settings';

/** Through the menu, as a user would: the phone reaches Equipment and Settings through MORE. */
async function open(to: NavPage) {
  if (phone && (to === 'equipment' || to === 'settings')) {
    await navLink(copy.nav.more).click();
    await expect(heading(copy.nav.more)).toBeVisible();
    await page.getByRole('main').getByRole('link', { name: copy.nav[to], exact: true }).click();
  } else {
    await navLink(phone && to === 'dashboard' ? copy.nav.home : copy.nav[to]).click();
  }
  await expect(heading(copy.nav[to])).toBeVisible();
}

async function logOut() {
  if (phone) {
    await navLink(copy.nav.more).click();
  }
  await button(copy.frame.logOut).click();
  await expect(heading(copy.login.title)).toBeVisible();
}

async function logIn(password: string) {
  await field(copy.login.username).fill(USERNAME);
  await page.getByLabel(copy.login.password, { exact: true }).fill(password);
  await button(copy.login.logIn).click();
}

/** The stored record, asked over the API's own session. */
async function stored(wanted: (record: PulledRecord) => boolean): Promise<PulledRecord> {
  const response = await api.get('/api/v1/changes?since=0&limit=500');
  expect(response.ok()).toBe(true);
  const found = ((await response.json()) as ChangesPage).records.find(wanted);
  if (found === undefined) throw new Error('the record is not stored');
  return found;
}

const byId = (id: string) => stored((record) => record.id === id);

/** All of the text is drawn: nothing of it is cut off sideways, as an ellipsis does. */
async function expectWhole(text: Locator) {
  const cut = await text.evaluate((element) => {
    // The walk is typed for Node, without the DOM's own names.
    const box = element as unknown as Record<'scrollWidth' | 'clientWidth', number>;
    return box.scrollWidth - box.clientWidth;
  });
  expect(cut, `${await text.textContent()} is cut off`).toBe(0);
}

/**
 * The back link, the status and SAVE stand side by side inside the top bar: none over another, none off the screen.
 * The status may take two lines.
 */
async function expectTopBarApart(control: Locator) {
  const bar = page.locator('[data-component="SbPage"] > [data-part="bar"]');
  const [around, back, status, action] = await Promise.all(
    [bar, bar.getByRole('link'), bar.getByRole('status'), control].map(async (each) => (await each.boundingBox())!),
  );
  expect(back!.x + back!.width, 'the back link reaches the status').toBeLessThanOrEqual(status!.x);
  expect(status!.x + status!.width, 'the status reaches SAVE').toBeLessThanOrEqual(action!.x);
  expect(action!.x + action!.width, 'SAVE leaves the screen').toBeLessThanOrEqual(page.viewportSize()!.width);
  for (const box of [back!, status!, action!]) {
    expect(box.y).toBeGreaterThanOrEqual(around!.y);
    expect(box.y + box.height).toBeLessThanOrEqual(around!.y + around!.height);
  }
}

/** How the top bar's back label is laid out: its lines, and the words that are split between two of them. */
function backLabel() {
  return page.locator('[data-component="SbPage"] > [data-part="bar"] [data-part="back"] > span').evaluate((element) => {
    // The walk is typed for Node, without the DOM's own names.
    type Range = {
      setStart(node: unknown, at: number): void;
      setEnd(node: unknown, at: number): void;
      getClientRects(): ArrayLike<{ top: number }>;
    };
    const { firstChild: text, ownerDocument } = element as unknown as {
      firstChild: { textContent: string };
      ownerDocument: { createRange(): Range };
    };
    const tops = new Set<number>();
    const broken: string[] = [];
    for (const word of text.textContent.matchAll(/\S+/g)) {
      const range = ownerDocument.createRange();
      range.setStart(text, word.index);
      range.setEnd(text, word.index + word[0].length);
      const own = new Set(Array.from(range.getClientRects(), (rect) => Math.round(rect.top)));
      if (own.size > 1) broken.push(word[0]);
      for (const top of own) tops.add(top);
    }
    return { lines: tops.size, broken };
  });
}

/** A short parent's name stays on one line, whatever the status and the action beside it need. */
async function expectBackOnOneLine() {
  expect(await backLabel(), 'the back label').toEqual({ lines: 1, broken: [] });
}

/**
 * Loads the page anew and waits until the app is in: past the boot check (its brand heading alone), the app frame with
 * its menu. That wait has no time of its own, only the test's: a busy machine can make the boot slow.
 */
async function reload() {
  await page.reload();
  await expect(page.getByRole('navigation', { name: copy.nav.main })).toBeVisible({ timeout: 0 });
}

/** SAVE, then wait until the server holds `expected` and the page has nothing unsaved; then load the page anew. */
async function save(control: Locator, read: () => Promise<unknown>, expected: unknown) {
  await control.click();
  await expect.poll(read).toEqual(expected);
  await expect(control).toBeDisabled();
  await reload();
}

// Playwright wants the fixtures' pattern, empty as it is.
// eslint-disable-next-line no-empty-pattern
test('first account', async ({}, info) => {
  const size = SIZES.find((each) => each.name === info.project.name)!;
  const token = process.env[size.tokenVar];
  expect(token !== undefined && token !== '', 'the setup token was read').toBe(true);

  await page.goto('/');
  await expect(heading(copy.login.firstAccount)).toBeVisible();
  await shot('first-account');
  await field(copy.login.username).fill(USERNAME);
  await page.getByLabel(copy.login.password, { exact: true }).fill(PASSWORD);
  // A failed fill would quote the token in Playwright's call log.
  await field(copy.login.setupToken)
    .fill(token!)
    .catch(() => {
      throw new Error('the setup token field could not be filled');
    });
  await button(copy.login.createAccount).click();
  await expect(heading(copy.dashboard.title)).toBeVisible();

  const login = await api.post('/api/v1/login', { data: { username: USERNAME, password: PASSWORD } });
  expect(login.status()).toBe(200);
});

test('dashboard', async () => {
  const words = copy.dashboard;
  const region = (name: string) => page.getByRole('region', { name, exact: true });
  for (const name of [words.thisWeek, words.next, words.lastSession, words.trainingDays]) {
    await expect(region(name)).toBeVisible();
  }
  await expect(page.getByText(words.ofTarget(2), { exact: true })).toBeVisible();
  await expect(page.getByText(words.noSession)).toBeVisible();
  await expect(region(words.trainingDays).getByRole('group')).toBeVisible();

  // One composed page, as the device's HOME: THIS WEEK and LAST SESSION side by side, the training days under them,
  // NEXT at the foot.
  const [week, last, days, next] = await Promise.all(
    [words.thisWeek, words.lastSession, words.trainingDays, words.next].map(async (name) => (await region(name).boundingBox())!),
  );
  expect(last!.x, 'LAST SESSION is beside THIS WEEK').toBeGreaterThanOrEqual(week!.x + week!.width);
  expect(Math.abs(last!.y - week!.y), 'both start on one line').toBeLessThan(1);
  expect(days!.y, 'the training days are under both').toBeGreaterThanOrEqual(
    Math.max(week!.y + week!.height, last!.y + last!.height),
  );
  expect(next!.y, 'NEXT is at the foot').toBeGreaterThanOrEqual(days!.y + days!.height);

  // THIS WEEK is the one big number (a new server has no session, so LAST SESSION shows words, not a figure).
  const hero = await region(words.thisWeek)
    .locator('[data-component="SbText"][data-variant="display"]')
    .evaluate((element) => {
      // The walk is typed for Node, without the DOM's own names.
      const { getComputedStyle } = globalThis as unknown as { getComputedStyle(e: unknown): { fontSize: string } };
      return parseFloat(getComputedStyle(element).fontSize);
    });
  expect(hero).toBe(72);

  // The bar: one slim link and the OTHER ROUTINE chevron after it, its words whole; on a phone it runs to the screen's
  // edges.
  const bar = region(words.next).getByRole('link');
  await expect(bar).toHaveCount(1);
  const chevron = region(words.next).getByRole('button', { name: words.otherRoutine.label, exact: true });
  await expect(region(words.next).getByRole('button')).toHaveCount(1);
  await expect(chevron).toBeVisible();
  await expect(region(words.next).getByRole('img')).toHaveCount(0);
  const barBox = (await bar.boundingBox())!;
  expect(barBox.height).toBeGreaterThanOrEqual(72);
  // Its text lines up with the page's edge at every width (web-app.md).
  const barLabel = bar.getByText(words.next, { exact: true });
  const textEdge = async () => [(await barLabel.boundingBox())!.x, (await region(words.thisWeek).boundingBox())!.x];
  {
    const [label, edge] = await textEdge();
    expect(label, "the bar's text starts at the page edge").toBe(edge);
  }
  if (phone) {
    expect(barBox.x).toBe(0);
    const end = (await chevron.boundingBox())!;
    expect(end.x + end.width).toBe(page.viewportSize()!.width);
  } else {
    // Its line keeps to the page's edges, as the header's does; only the hover runs past them.
    expect(next!.x, 'the line starts at the page edge').toBe(week!.x);
    expect(barBox.x).toBeLessThan(next!.x);
    // At a medium width the top bar's line spans the window, and so does the bar's.
    const size = page.viewportSize()!;
    await page.setViewportSize({ width: 700, height: size.height });
    await expect(page.locator('[data-component="SbPage"]')).toHaveAttribute('data-width', 'medium');
    const medium = (await region(words.next).boundingBox())!;
    expect([medium.x, medium.width], 'the line at 700 px').toEqual([0, 700]);
    const [label, edge] = await textEdge();
    expect(label, "the bar's text starts at the page edge at 700 px").toBe(edge);
    await page.setViewportSize(size);
    await expect(page.locator('[data-component="SbPage"]')).toHaveAttribute('data-width', 'wide');
  }
  for (const text of await bar.locator('[data-component="SbText"]').all()) await expectWhole(text);
  // Nothing is wider than the window.
  const sideways = await page.evaluate(() => {
    const { document } = globalThis as unknown as {
      document: { querySelectorAll(s: string): ArrayLike<{ scrollWidth: number; clientWidth: number }> };
    };
    return Array.from(document.querySelectorAll('[data-component="SbScroll"]'), (e) => e.scrollWidth - e.clientWidth);
  });
  expect(Math.max(0, ...sideways), 'the page scrolls sideways').toBe(0);
  await shot('dashboard');

  // The bar opens its routine's session page, which starts nothing.
  await bar.click();
  await expect(page).toHaveURL(/\/session\?routine=[0-9a-f]{32}&variant=1$/);
  await page.goBack();
  await expect(heading(words.title)).toBeVisible();
});

test('every page in the menu', async () => {
  await open('stats');
  await expect(heading(copy.stats.consistency, 2)).toBeVisible();
  await shot('stats');

  await open('routines');
  await expect(page.getByRole('list', { name: copy.routines.list }).getByRole('link')).toHaveCount(2);
  await shot('routines');

  await open('exercises');
  await expect(page.getByRole('searchbox', { name: copy.exercises.search, exact: true })).toBeVisible();
  await shot('exercises');

  await open('equipment');
  await expect(heading(copy.equipment.plates, 2)).toBeVisible();
  await shot('equipment');

  await open('settings');
  for (const name of [copy.settings.training, copy.settings.devices, copy.settings.accounts]) {
    await expect(heading(name, 2)).toBeVisible();
  }
  await expect(page.getByRole('main').getByText(copy.settings.you)).toBeVisible();
  await expect(page.getByRole('main').getByText(copy.frame.noDevice)).toBeVisible();
  await shot('settings');

  if (phone) {
    await navLink(copy.nav.more).click();
    await expect(heading(copy.nav.more)).toBeVisible();
    await shot('more');
  }
  await open('dashboard');
});

test('an exercise is renamed and renamed back', async () => {
  const record = await stored((each) => each.kind === 'exercise' && !each.hidden);
  const before = record.data.name as string;
  const after = `${before} e2e`;
  const name = async () => (await byId(record.id)).data.name;

  if (phone) {
    for (const [path, shotName] of [['/exercises/new', 'exercise-new'], ['/routines/new', 'routine-new']] as const) {
      await page.goto(path);
      await expect(page.getByRole('status')).not.toBeEmpty();
      await shot(shotName);
      await expectBackOnOneLine();
    }
    await page.goto('/');
  }

  await open('exercises');
  await page.locator(`a[href="/exercises/${record.id}"]`).click();
  const input = field(copy.exercises.name);
  await expect(input).toHaveValue(before);
  if (phone) {
    // One field under the other: no field takes a height of its own.
    const equipment = (await page.getByRole('combobox', { name: copy.exercises.equipment, exact: true }).boundingBox())!;
    const rest = (await page.getByRole('group', { name: copy.exercises.rest, exact: true }).boundingBox())!;
    expect(rest.y - (equipment.y + equipment.height)).toBeLessThan(32);
  }
  await shot('exercise');

  await input.fill(after);
  if (phone) {
    await expect(page.getByRole('status')).toHaveText(copy.unsaved);
    await shot('exercise-unsaved');
    await expectBackOnOneLine();
  }
  // Named after the stored exercise, so it changes with each save.
  await button(copy.exercises.saveLabel(before)).click();
  await expect.poll(name).toBe(after);
  await expect(button(copy.exercises.saveLabel(after))).toBeDisabled();
  await reload();
  await expect(input).toHaveValue(after);

  await input.fill(before);
  await button(copy.exercises.saveLabel(after)).click();
  await expect.poll(name).toBe(before);
  await expect(button(copy.exercises.saveLabel(before))).toBeDisabled();
  await reload();
  await expect(input).toHaveValue(before);
});

test("an exercise's steps are read, changed and put back", async () => {
  const record = await stored(
    (each) => each.kind === 'exercise' && !each.hidden && typeof each.data.how === 'string' && each.data.how !== '',
  );
  const before = record.data.how as string;
  const after = `${before}\n6. Breathe out on the way up.`;
  const how = async () => (await byId(record.id)).data.how;

  await open('exercises');
  await page.locator(`a[href="/exercises/${record.id}"]`).click();
  const steps = field(copy.exercises.steps);
  // The seeded steps arrive from the server, one per line, after the note.
  await expect(steps).toHaveValue(before);
  const note = (await field(copy.exercises.note).boundingBox())!;
  expect((await steps.boundingBox())!.y).toBeGreaterThan(note.y);
  await steps.scrollIntoViewIfNeeded();
  await shot('exercise-steps', { fullPage: false });

  await steps.fill(after);
  await button(copy.exercises.saveLabel(record.data.name as string)).click();
  await expect.poll(how).toBe(after);
  await reload();
  await expect(steps).toHaveValue(after);

  await steps.fill(before);
  await button(copy.exercises.saveLabel(record.data.name as string)).click();
  await expect.poll(how).toBe(before);

  // The routine editor shows a routine's exercise's steps after its note: the wide panel, the phone's sub-view.
  type Item = { exercise_id?: string };
  const routine = await stored((each) => each.kind === 'routine' && !each.hidden);
  const first = (routine.data.items as Item[]).find((item) => item.exercise_id !== undefined)!;
  const exercise = await byId(first.exercise_id!);
  await open('routines');
  await page.locator(`a[href="/routines/${routine.id}"]`).click();
  await expect(heading(routine.data.name as string)).toBeVisible();
  if (phone) await page.locator(`[data-row="main:${first.exercise_id}:0"]`).click();
  const routineSteps = field(copy.exercises.steps);
  await expect(routineSteps).toHaveValue(exercise.data.how as string);
  await routineSteps.scrollIntoViewIfNeeded();
  await shot('routine-steps', { fullPage: false });
});

test("a routine's rest is changed", async () => {
  type Item = { exercise_id?: string; rest_s?: number };
  const routine = await stored((each) => each.kind === 'routine' && !each.hidden);
  const first = (routine.data.items as Item[]).find((item) => item.exercise_id !== undefined)!;
  const exercise = (await byId(first.exercise_id!)).data.name as string;
  const name = routine.data.name as string;
  const before = first.rest_s!;
  const after = before + 15;
  const rest = async () =>
    ((await byId(routine.id)).data.items as Item[]).find((item) => item.exercise_id === first.exercise_id)!.rest_s;
  const control = button(copy.routines.saveLabel(name));

  await open('routines');
  await page.locator(`a[href="/routines/${routine.id}"]`).click();
  await expect(heading(name)).toBeVisible();
  await shot('routine');

  if (phone) {
    // The exercise's own sub-view, which a reload keeps open.
    await page.locator(`[data-row="main:${first.exercise_id}:0"]`).click();
    await expect(heading(exercise)).toBeVisible();
    // The routine's rest comes before the exercise's own, which has the same names.
    await button(copy.exercises.restLonger).first().click();
    await expect(spin(copy.routines.rest).first()).toHaveAttribute('aria-valuenow', String(after));
    await shot('routine-exercise');
    await expectBackOnOneLine();
    await expect(page.getByRole('status')).toHaveText(copy.unsaved);
    await expectWhole(page.getByRole('status'));
    await expectWhole(heading(exercise));
    await expectTopBarApart(control);
    await save(control, rest, after);
    await expect(spin(copy.routines.rest).first()).toHaveAttribute('aria-valuenow', String(after));

    // The sub-view's back link is the routine's name, up to 40 characters.
    let current = name;
    for (const long of ['Upper body day A', 'Upper body strength and conditioning A']) {
      await page.getByRole('link', { name: current, exact: true }).click();
      await page.locator('[data-row="name"]').click();
      await field(copy.routines.rowName).fill(long);
      await field(copy.routines.rowName).press('Enter');
      // SAVE is named after the stored routine, so its name changes with this save.
      await button(copy.routines.saveLabel(current)).click();
      await expect.poll(async () => (await byId(routine.id)).data.name).toBe(long);
      await expect(button(copy.routines.saveLabel(long))).toBeDisabled();
      await reload();
      current = long;
      await page.locator(`[data-row="main:${first.exercise_id}:0"]`).click();
      await button(copy.exercises.restLonger).first().click();
      await expect(page.getByRole('status')).toHaveText(copy.unsaved);
      await expectWhole(page.getByRole('status'));
      await expectTopBarApart(button(copy.routines.saveLabel(long)));
      await shot(`routine-exercise-${long.length}`);
      expect((await backLabel()).broken, 'words split in the back label').toEqual([]);
      const value = Number(await spin(copy.routines.rest).first().getAttribute('aria-valuenow'));
      await save(button(copy.routines.saveLabel(long)), rest, value);
    }
  } else {
    const input = field(copy.routines.restLabel(exercise));
    await input.fill(String(after));
    await input.press('Enter');
    await save(control, rest, after);
    await expect(input).toHaveValue(String(after));
  }
});

test("a routine's exercises are reordered by dragging", async () => {
  type Item = { exercise_id?: string; variant_block?: true };
  const routine = await stored(
    (each) => each.kind === 'routine' && !each.hidden && (each.data.items as Item[])[0]?.exercise_id !== undefined,
  );
  const items = routine.data.items as Item[];
  const order = (list: Item[]) => list.map((item) => item.exercise_id ?? 'block');
  const labelOf = async (item: Item) =>
    item.exercise_id === undefined
      ? copy.routines.moveBlock
      : copy.routines.moveLabel((await byId(item.exercise_id)).data.name as string);
  const name = routine.data.name as string;
  const expected = order([items[1]!, items[0]!, ...items.slice(2)]);

  await open('routines');
  await page.locator(`a[href="/routines/${routine.id}"]`).click();
  await expect(heading(name)).toBeVisible();
  if (phone) await button(copy.routines.reorder).click();
  const grip = button(await labelOf(items[0]!));
  const next = button(await labelOf(items[1]!));
  await next.scrollIntoViewIfNeeded();
  const row = (control: Locator) => control.locator('xpath=ancestor::li[@data-drag-row][1]');
  const from = (await grip.boundingBox())!;
  const own = (await row(grip).boundingBox())!;
  const past = (await row(next).boundingBox())!;
  const x = from.x + from.width / 2;
  const y = from.y + from.height / 2;
  // Down until its bottom is past the next row's middle.
  const dy = past.y + past.height / 2 - (own.y + own.height) + 12;
  /** The next row has glided up into the dragged row's place. */
  const expectRoomMade = () =>
    expect
      .poll(async () => {
        const transform = await row(next).evaluate(
          (element) =>
            // The walk is typed for Node, without the DOM's own names.
            (globalThis as unknown as { getComputedStyle(e: unknown): { transform: string } }).getComputedStyle(element)
              .transform,
        );
        return Number(/^matrix\(1, 0, 0, 1, 0, (-?[\d.]+)\)$/.exec(transform)?.[1] ?? 0);
      })
      .toBeCloseTo(-own.height, 0);

  if (phone) {
    // A finger, as Chromium's touch input gives it: pointer events of type touch.
    const cdp = await page.context().newCDPSession(page);
    const touch = (type: 'touchStart' | 'touchMove' | 'touchEnd', at: number) =>
      cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y: at }] });
    await touch('touchStart', y);
    for (let step = 1; step <= 10; step += 1) await touch('touchMove', y + (dy * step) / 10);
    await expect(row(grip)).toHaveAttribute('data-drag', 'lifted');
    await expectRoomMade();
    await shot('routine-dragging', { fullPage: false });
    await touch('touchEnd', y + dy);
    await cdp.detach();
  } else {
    await page.mouse.move(x, y);
    await page.mouse.down();
    await page.mouse.move(x, y + dy, { steps: 10 });
    await expect(row(grip)).toHaveAttribute('data-drag', 'lifted');
    await expectRoomMade();
    await shot('routine-dragging', { fullPage: false });
    await page.mouse.up();
  }
  await expect(row(grip)).not.toHaveAttribute('data-drag');
  await expect(page.getByRole('status')).toHaveText(copy.unsaved);
  if (phone) {
    await shot('routine-dropped');
    // Only the content scrolls: nothing in REORDER (its hidden buttons) reaches past the window.
    const overflow = await page.evaluate(() => {
      const root = (globalThis as unknown as { document: { documentElement: { scrollHeight: number } } }).document;
      return root.documentElement.scrollHeight - (globalThis as unknown as { innerHeight: number }).innerHeight;
    });
    expect(overflow, 'the page itself scrolls').toBeLessThanOrEqual(0);
    await button(copy.routines.done).click();
  }
  await save(button(copy.routines.saveLabel(name)), async () => order((await byId(routine.id)).data.items as Item[]), expected);
  await expect(heading(name)).toBeVisible();
});

test('a drag near the edge scrolls the page, and a cancel puts the row back', async () => {
  const routine = await stored((each) => each.kind === 'routine' && !each.hidden && each.data.name === 'Routine B');
  const before = routine.data.items;
  const scroller = page.locator('main[data-part="content"] > [data-component="SbScroll"]');
  const scrolled = () => scroller.evaluate((element) => (element as unknown as { scrollTop: number }).scrollTop);
  await expect(heading(routine.data.name as string)).toBeVisible();
  if (phone) await button(copy.routines.reorder).click();
  await scroller.evaluate((element) => {
    (element as unknown as { scrollTop: number }).scrollTop = 0;
  });
  const grip = page.locator(phone ? '[data-row^="move:"]' : '[data-move]').first();
  const from = (await grip.boundingBox())!;
  const view = (await scroller.boundingBox())!;
  const x = from.x + from.width / 2;
  const y = from.y + from.height / 2;
  const edge = view.y + view.height - 10;

  if (phone) {
    const cdp = await page.context().newCDPSession(page);
    const touch = (type: 'touchStart' | 'touchMove' | 'touchCancel', at: number) =>
      cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchCancel' ? [] : [{ x, y: at }] });
    await touch('touchStart', y);
    await touch('touchMove', y + 20);
    await touch('touchMove', edge);
    await expect.poll(scrolled).toBeGreaterThan(0);
    await touch('touchCancel', edge);
    await cdp.detach();
  } else {
    await page.mouse.move(x, y);
    await page.mouse.down();
    await page.mouse.move(x, y + 20);
    await page.mouse.move(x, edge, { steps: 5 });
    await expect.poll(scrolled).toBeGreaterThan(0);
    await page.keyboard.press('Escape');
    await page.mouse.up();
  }
  await expect(page.locator('[data-drag]')).toHaveCount(0);
  await expect(page.getByRole('status')).not.toHaveText(copy.unsaved);
  expect((await byId(routine.id)).data.items).toEqual(before);
  if (phone) await button(copy.routines.done).click();
});

test("a plate's count is changed", async () => {
  const plate = await stored((each) => each.kind === 'weight_chip' && !each.hidden);
  const plateName = copy.equipment.kgValue(formatKg(plate.data.weight_g as number));
  const after = (plate.data.count as number) + 1;
  const count = spin(copy.equipment.platesOwned(plateName));

  await open('equipment');
  await button(copy.equipment.morePlates(plateName)).click();
  await expect(count).toHaveAttribute('aria-valuenow', String(after));
  await save(button(copy.equipment.saveLabel), async () => (await byId(plate.id)).data.count, after);
  await expect(count).toHaveAttribute('aria-valuenow', String(after));
  await shot('equipment-saved');
});

test('the weekly target is changed', async () => {
  const target = async () => (await stored((each) => each.kind === 'settings')).data.weekly_target;
  const after = ((await target()) as number) + 1;
  const value = spin(copy.settings.weeklyTarget);

  await open('settings');
  await button(copy.settings.raiseTarget).click();
  await expect(value).toHaveAttribute('aria-valuenow', String(after));
  await save(button(copy.save), target, after);
  await expect(value).toHaveAttribute('aria-valuenow', String(after));
  await shot('settings-saved');

  await open('dashboard');
  await expect(page.getByText(copy.dashboard.ofTarget(after), { exact: true })).toBeVisible();
});

/** Records written over the API, all new or each over the version it read. */
async function write(records: { id: string; kind: string; hidden?: boolean; data: unknown; base?: number }[]) {
  const response = await api.post('/api/v1/records', {
    data: {
      records: records.map(({ id, kind, hidden = false, data, base = 0 }) => ({ id, kind, hidden, data, base_change_no: base })),
    },
  });
  expect(response.ok(), await response.text()).toBe(true);
}

/** A session of the routine whose one set was logged at `atMs`, as the device writes it. */
function doneAt(routine: PulledRecord, atMs: number) {
  const id = randomBytes(16).toString('hex');
  const at = new Date(atMs);
  const day = [at.getFullYear(), at.getMonth() + 1, at.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
  const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
  return [
    { id, kind: 'session', data: { routine_id: routine.id, variant: 1, started_at_ms: atMs, day } },
    {
      id: randomBytes(16).toString('hex'),
      kind: 'set',
      data: { session_id: id, exercise_id: exercise, set_no: 1, weight_g: 10_000, reps: 10, logged_at_ms: atMs },
    },
  ];
}

/** The bar's words are whole and it stays inside the window. */
async function expectBarWhole(bar: Locator) {
  const box = (await bar.boundingBox())!;
  expect(box.x + box.width, 'the bar leaves the window').toBeLessThanOrEqual(page.viewportSize()!.width);
  for (const text of await bar.locator('[data-component="SbText"]').all()) await expectWhole(text);
}

test('the dashboard bar with a long name: a reason, then a running session', async () => {
  const words = copy.dashboard;
  const long = 'Heavy upper body and posterior chain day';
  // Routine A may have a long name already (the phone's routine walk gives it one).
  const b = await stored((r) => r.kind === 'routine' && !r.hidden && r.data.name === 'Routine B');
  const a = await stored((r) => r.kind === 'routine' && !r.hidden && r.id !== b.id);
  const rotation = await stored((r) => r.kind === 'rotation');
  // Without the rotation the most rested routine is next, with its reason: A, done 5 days ago, after B 3 h ago.
  await write([
    { id: a.id, kind: 'routine', data: { ...a.data, name: long }, base: a.change_no },
    { id: rotation.id, kind: 'rotation', hidden: true, data: rotation.data, base: rotation.change_no },
    ...doneAt(a, Date.now() - 5 * 86_400_000),
    ...doneAt(b, Date.now() - 3 * 3_600_000),
  ]);
  await reload();
  const next = page.getByRole('region', { name: words.next, exact: true });
  await expect(next.getByText(long)).toBeVisible();
  // The reason, on the label line or under NEXT, never cut.
  await expect(next.getByText(/rested \d+ days$/)).toBeVisible();
  await expectBarWhole(next);
  await shot('dashboard-reason');

  await write(doneAt(a, Date.now()));
  await reload();
  const running = page.getByRole('region', { name: words.inProgress, exact: true });
  await expect(running.getByText(words.setsLogged(1), { exact: true })).toBeVisible();
  await expect(running.getByText(long)).toBeVisible();
  await expectBarWhole(running);
  await shot('dashboard-running');
});

test('log out, a wrong password, log in', async () => {
  await logOut();
  await shot('log-in');

  await logIn(`${PASSWORD}x`);
  await expect(page.getByRole('alert')).toHaveText(copy.login.wrongLogin);
  await shot('wrong-password');

  await logIn(PASSWORD);
  await expect(heading(copy.dashboard.title)).toBeVisible();
});

test('a session the server has ended lands on LOG IN', async () => {
  const cookies = await page.context().cookies();
  const other = await request.newContext({
    baseURL: test.info().project.use.baseURL,
    extraHTTPHeaders: { cookie: cookies.map(({ name, value }) => `${name}=${value}`).join('; ') },
  });
  expect((await other.post('/api/v1/logout')).status()).toBe(204);
  await other.dispose();

  await navLink(copy.nav.stats).click();
  await expect(heading(copy.login.title)).toBeVisible();
  await page.reload();
  await expect(heading(copy.login.title)).toBeVisible();
  await shot('session-lost');
});
