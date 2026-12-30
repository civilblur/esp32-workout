/**
 * The layout spec, after the motion and session specs on the desktop walk's server (the motion spec's seeded weeks give
 * Stats something to scroll).
 * In its own Chromium with real scrollbars (the default headless one hides them, and a 15 px scrollbar is what these
 * checks are about), at the tablet and desktop sizes as well as the walk's two:
 * - one scroll per page (RESPONSIVE.md): the document never scrolls, and at most one element does, but for a list and
 *   its editor side by side: two panes, then, and nothing else;
 * - side by side, picking a row far down moves neither the list nor the page;
 * - a select opens a popover in view under (or over) its field, or a sheet on a phone, and is picked by the keyboard;
 * - the width never switches back and forth just over a threshold (908 and 604 px);
 * - an editor's SAVE stays in view, and takes a click, however far the editor is scrolled;
 * - on a tablet (900 to 1279 px) the menu rail's menu opens and closes, and an editor is in view beside or over its
 *   list;
 * - the session page keeps its two columns on a tablet, and with the offline banner up LOG SET stays whole and clear of
 *   it, on short windows too;
 * - the session detail's set editor is a panel where it does not fit beside the list.
 *
 * The page's own code is run as strings, in the browser.
 */
import { randomBytes } from 'node:crypto';

import { chromium, expect, test, type Browser, type BrowserContext, type Page } from '@playwright/test';

import type { ChangesPage, PulledRecord } from '../src/api/types';
import { copy } from '../src/app/copy';
import { sbMessagesEn } from '../src/ds/locales/en';

test.describe.configure({ mode: 'serial' });

let browser: Browser;
let paths: string[] = [];
/** The session logged for these checks: running, one set in it. */
let sessionPath = '';
/** The running session and an exercise of it: a set logged now starts a rest. */
let running = { sessionId: '', exerciseId: '' };

const SIZES = [
  { width: 1280, height: 800 },
  { width: 1440, height: 900 },
  { width: 1024, height: 1366 },
  { width: 908, height: 1000 },
  { width: 390, height: 844 },
];

async function signedIn(size: { width: number; height: number }): Promise<BrowserContext> {
  const phone = size.width < 600;
  const context = await browser.newContext({
    baseURL: test.info().project.use.baseURL,
    viewport: size,
    isMobile: phone,
    hasTouch: phone,
    reducedMotion: 'reduce',
  });
  const login = await context.request.post('/api/v1/login', {
    data: { username: 'e2e', password: process.env.E2E_PASSWORD },
  });
  expect(login.status()).toBe(200);
  return context;
}

test.beforeAll(async () => {
  browser = await chromium.launch({ ignoreDefaultArgs: ['--hide-scrollbars'] });
  const context = await signedIn(SIZES[0]!);
  const changes = (await (await context.request.get('/api/v1/changes?since=0&limit=500')).json()) as ChangesPage;
  const shown = (kind: string) => changes.records.find((r: PulledRecord) => r.kind === kind && !r.hidden)!;
  // A running session with its rest counting down, the tallest the session page gets.
  const routine = shown('routine');
  const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
  const id = randomBytes(16).toString('hex');
  const atMs = Date.now();
  const at = new Date(atMs);
  const day = [at.getFullYear(), at.getMonth() + 1, at.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
  const logged = await context.request.post('/api/v1/records', {
    data: {
      records: [
        { id, kind: 'session', data: { routine_id: routine.id, variant: 1, started_at_ms: atMs, day } },
        {
          id: randomBytes(16).toString('hex'),
          kind: 'set',
          data: { session_id: id, exercise_id: exercise, set_no: 1, weight_g: 10_000, reps: 8, logged_at_ms: atMs },
        },
      ].map((record) => ({ ...record, hidden: false, base_change_no: 0 })),
    },
  });
  expect(logged.ok(), await logged.text()).toBe(true);
  sessionPath = `/sessions/${id}`;
  running = { sessionId: id, exerciseId: exercise! };
  await context.close();
  const other = changes.records.find((r) => r.kind === 'routine' && !r.hidden && r.id !== routine.id)!;
  paths = [
    '/',
    '/stats',
    '/routines',
    `/routines/${shown('routine').id}`,
    '/exercises',
    `/exercises/${shown('exercise').id}`,
    '/equipment',
    '/settings',
    '/session',
    `/session?routine=${other.id}`,
    sessionPath,
  ];
});

test.afterAll(async () => {
  await browser?.close();
});

/**
 * Every element that scrolls up and down now (overflow auto or scroll, more content than room), and the document. One
 * inside an open layer (an editor panel over its list) is marked `layer`: the layer is a scroll of its own over the page.
 * A list's or its editor's pane, side by side, is marked `pane`.
 */
const SCROLLERS = `(() => {
  const found = [];
  const root = document.scrollingElement;
  if (root.scrollHeight > root.clientHeight) found.push('the document ' + root.scrollHeight + '/' + root.clientHeight);
  for (const element of document.querySelectorAll('body *')) {
    const overflow = getComputedStyle(element).overflowY;
    if ((overflow === 'auto' || overflow === 'scroll') && element.clientHeight > 0 && element.scrollHeight > element.clientHeight + 1) {
      const where = element.closest('[data-component]')?.getAttribute('data-component') ?? element.tagName;
      const layer = element.closest('dialog[open]') ? 'layer ' : element.hasAttribute('data-pane') ? 'pane ' : '';
      found.push(layer + where + ' ' + element.scrollHeight + '/' + element.clientHeight);
    }
  }
  return found;
})()`;

for (const size of SIZES) {
  test(`one scroll per page at ${size.width} × ${size.height}`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    for (const path of paths) {
      await page.goto(path);
      await expect(page.getByRole('heading', { level: 1 }).first()).toBeVisible();
      // The page's data is in: nothing is loading any more.
      await page.waitForLoadState('networkidle');
      const scrollers = await page.evaluate<string[]>(SCROLLERS);
      expect(scrollers.filter((s) => s.startsWith('the document')), `${path}: the document scrolls`).toEqual([]);
      // One for the page, and one for a layer over it; or, side by side, the two panes and nothing else.
      const layer = scrollers.filter((s) => s.startsWith('layer '));
      const panes = scrollers.filter((s) => s.startsWith('pane '));
      const own = scrollers.filter((s) => !s.startsWith('layer ') && !s.startsWith('pane '));
      expect(own.length, `${path}: ${own.join(', ')}`).toBeLessThanOrEqual(panes.length > 0 ? 0 : 1);
      expect(panes.length, `${path}: ${panes.join(', ')}`).toBeLessThanOrEqual(2);
      expect(layer.length, `${path}: ${layer.join(', ')}`).toBeLessThanOrEqual(1);
    }
    await context.close();
  });
}

for (const size of [
  { width: 908, height: 800 },
  { width: 604, height: 800 },
]) {
  test(`at ${size.width} px the width holds: no switching back and forth`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    for (const path of paths) {
      await page.goto(path);
      await page.waitForLoadState('networkidle');
      // Every frame for 2 s: a layout that flips shows two names here.
      const seen = await page.evaluate<string[]>(`new Promise((resolve) => {
        const seen = new Set();
        const start = performance.now();
        const look = () => {
          seen.add(document.querySelector('[data-component="SbWidthProvider"]')?.getAttribute('data-width'));
          if (performance.now() - start < 2000) requestAnimationFrame(look);
          else resolve([...seen]);
        };
        look();
      })`);
      expect(seen, path).toEqual([size.width >= 900 ? 'wide' : 'medium']);
    }
    await context.close();
  });
}

/** The page's own scroller to its end, and side by side each pane. */
const TO_THE_END = `(() => {
  for (const scroller of document.querySelectorAll('main [data-component="SbScroll"]')) {
    scroller.scrollTop = scroller.scrollHeight;
  }
})()`;

/** Every page with a SAVE: the routine editor, the exercise editor, the equipment and the settings. */
const editors = () => paths.filter((path) => /^\/(routines|exercises)\/./.test(path) || path === '/equipment' || path === '/settings');

for (const size of [
  { width: 1280, height: 800 },
  { width: 1024, height: 1366 },
  { width: 390, height: 844 },
]) {
  test(`at ${size.width} × ${size.height} SAVE stays in view at an editor's end`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    for (const path of editors()) {
      await page.goto(path);
      await page.waitForLoadState('networkidle');
      const save = page.getByRole('main').getByRole('button').filter({ hasText: new RegExp(`^${copy.save}$`) });
      await expect(save).toHaveCount(1);
      // The page's own scroller, to its end.
      await page.evaluate(TO_THE_END);
      await expect(save, path).toBeInViewport({ ratio: 1 });
      // Nothing lies over it: the point at its middle is the button itself.
      const box = (await save.boundingBox())!;
      const hit = await page.evaluate<boolean>(
        `!!document.elementFromPoint(${box.x + box.width / 2}, ${box.y + box.height / 2})?.closest('button')?.textContent?.includes(${JSON.stringify(copy.save)})`,
      );
      expect(hit, `${path}: SAVE is covered`).toBe(true);
      const name = page.getByRole('textbox', { name: copy.routines.name, exact: true });
      // Where the routine's name is on the editor's first view (not on a phone, which names it in a step of its own):
      // with a change, SAVE takes the click where it is (not saved here: the walk's data stays as it is).
      if (path.startsWith('/routines/') && (await name.count()) === 1) {
        const held = await name.inputValue();
        await name.fill(`${held} X`);
        await page.evaluate(TO_THE_END);
        await expect(save).toBeEnabled();
        await save.click({ trial: true });
        // Back as it was, so leaving asks nothing.
        await name.fill(held);
        await expect(save).toBeDisabled();
      }
    }
    await context.close();
  });
}

for (const size of [
  { width: 1024, height: 1366 },
  { width: 908, height: 1000 },
]) {
  test(`at ${size.width} × ${size.height} the menu rail and the editors (RESPONSIVE.md "Tablet")`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    await page.goto('/exercises');
    await page.waitForLoadState('networkidle');

    // The menu rail: its MENU opens the side menu itself, and Escape closes it, the focus back on MENU.
    const menu = page.getByRole('button', { name: sbMessagesEn.shell.openMenu });
    await expect(menu).toBeVisible();
    await menu.click();
    const layer = page.getByRole('dialog', { name: sbMessagesEn.shell.menu });
    await expect(layer.getByRole('link', { name: copy.nav.settings, exact: true })).toBeInViewport();
    await page.keyboard.press('Escape');
    await expect(layer).toHaveCount(0);
    await expect(menu).toBeFocused();
    // Picking an item goes there and closes it.
    await menu.click();
    await layer.getByRole('link', { name: copy.nav.equipment, exact: true }).click();
    await expect(page).toHaveURL(/\/equipment$/);
    await expect(layer).toHaveCount(0);
    await page.goto('/exercises');
    await page.waitForLoadState('networkidle');

    // The exercises and their editor do not fit side by side here: a row opens the editor as a panel, in view.
    await expect(page.getByRole('dialog')).toHaveCount(0);
    const row = page.getByRole('list', { name: copy.exercises.list }).getByRole('link').nth(3);
    await row.click();
    const panel = page.getByRole('dialog');
    await expect(panel.getByRole('textbox', { name: copy.exercises.name, exact: true })).toBeInViewport();
    await expect(panel.getByRole('button').filter({ hasText: new RegExp(`^${copy.save}$`) })).toBeInViewport();
    // A control focused from the keyboard with the panel's body scrolled to its end stops below the panel's header.
    const body = panel.locator('[data-component="SbScroll"]').first();
    await body.evaluate('(element) => { element.scrollTop = element.scrollHeight; }');
    await panel.getByRole('textbox').nth(1).focus();
    await body.evaluate('(element) => { element.scrollTop = element.scrollHeight; }');
    await page.keyboard.press('Shift+Tab');
    const title = (await panel.getByRole('heading').first().boundingBox())!;
    const focused = (await page.locator(':focus').boundingBox())!;
    expect(focused.y, 'the focused control is under the panel header').toBeGreaterThanOrEqual(title.y + title.height);
    await page.keyboard.press('Escape');
    await expect(page.getByRole('dialog')).toHaveCount(0);
    await expect(page).toHaveURL(/\/exercises$/);

    // A routine: its rows and the selected exercise do not fit side by side here either: the exercise is a panel.
    await page.goto(paths.find((path) => path.startsWith('/routines/'))!);
    await page.waitForLoadState('networkidle');
    const name = page.locator('main li [data-component="SbListRow"]').first();
    await name.click();
    const exercise = page.getByRole('dialog');
    await expect(exercise.getByText(copy.routines.appliesEverywhere)).toBeInViewport();
    // Its SAVE says what it saves: the whole routine.
    await expect(exercise.getByRole('button').filter({ hasText: copy.routines.saveRoutine })).toBeInViewport();
    // Back closes it (an entry of the page), the focus back on its row.
    await page.goBack();
    await expect(page.getByRole('dialog')).toHaveCount(0);
    await expect(name).toBeFocused();
    await context.close();
  });
}

test('at 1280 × 800 a control focused from the keyboard stops below the sticky page header (WCAG 2.4.11)', async () => {
  const context = await signedIn({ width: 1280, height: 800 });
  const page = await context.newPage();
  for (const path of editors().filter((each) => /^\/(routines|exercises)\//.test(each))) {
    await page.goto(path);
    await page.waitForLoadState('networkidle');
    // The editor's first two text fields: the second focused, then Shift+Tab back to the first from the end.
    const fields = page.getByRole('main').getByRole('textbox');
    await page.evaluate(TO_THE_END);
    await fields.nth(1).focus();
    await page.evaluate(TO_THE_END);
    await page.keyboard.press('Shift+Tab');
    const focused = page.locator(':focus');
    const header = (await page.locator('main [data-part="column"] > [data-part="header"]').first().boundingBox())!;
    const box = (await focused.boundingBox())!;
    expect(box.y, `${path}: the focused control is under the header`).toBeGreaterThanOrEqual(header.y + header.height - 1);
  }
  await context.close();
});

test('at 1240 × 900 the menu rail is shown and the exercises sit beside their editor (the rail reaches 1279 px)', async () => {
  const context = await signedIn({ width: 1240, height: 900 });
  const page = await context.newPage();
  await page.goto('/exercises');
  await page.waitForLoadState('networkidle');
  await expect(page.getByRole('button', { name: sbMessagesEn.shell.openMenu })).toBeVisible();
  // Side by side: the first exercise opens beside the list, no panel.
  await expect(page).toHaveURL(/\/exercises\/./);
  await expect(page.getByRole('dialog')).toHaveCount(0);
  await expect(page.getByRole('main').getByRole('textbox', { name: copy.exercises.name, exact: true })).toBeInViewport();
  await expect(page.getByRole('list', { name: copy.exercises.list })).toBeInViewport();
  await context.close();
});

test('at 1280 × 800 a row far down the exercises opens beside the list, and nothing moves', async () => {
  const context = await signedIn({ width: 1280, height: 800 });
  const page = await context.newPage();
  await page.goto('/exercises');
  await page.waitForLoadState('networkidle');
  const list = page.locator('[data-pane="start"]');
  const editor = page.locator('[data-pane="end"]');
  await expect(list).toHaveCount(1);
  // Each pane reaches the window's bottom edge, under the page's header.
  for (const pane of [list, editor]) {
    const box = (await pane.boundingBox())!;
    expect(Math.round(box.y + box.height)).toBe(800);
  }
  const top = (pane: string) => page.evaluate<number>(`document.querySelector('[data-pane="${pane}"]').scrollTop`);
  // A function, not a string: a string is evaluated as an expression and never called.
  await list.evaluate((element) => {
    const pane = element as unknown as { scrollTop: number; scrollHeight: number };
    pane.scrollTop = pane.scrollHeight;
  });
  const scrolled = await top('start');
  expect(scrolled, 'the list has something to scroll').toBeGreaterThan(0);
  // The list's head stays at the pane's top.
  await expect(page.getByRole('searchbox')).toBeInViewport();
  const last = page.getByRole('list', { name: copy.exercises.list }).getByRole('link').last();
  const name = (await last.getAttribute('aria-label'))!.split(',')[0]!;
  await last.click();
  await expect(page.getByRole('main').getByRole('textbox', { name: copy.exercises.name, exact: true })).toHaveValue(name);
  expect(await top('start')).toBe(scrolled);
  expect(await top('end')).toBe(0);
  expect(await page.evaluate<number>(`document.querySelector('main [data-component="SbScroll"]').scrollTop`)).toBe(0);
  await expect(page.getByRole('main').getByRole('button').filter({ hasText: new RegExp(`^${copy.save}$`) })).toBeInViewport();
  await context.close();
});

for (const size of [
  { width: 1280, height: 800 },
  { width: 1024, height: 1366 },
  { width: 390, height: 844 },
]) {
  test(`at ${size.width} × ${size.height} PRIMARY opens its list in view and the keyboard picks`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    const exercise = paths.find((path) => /^\/exercises\/./.test(path))!;
    await page.goto(exercise);
    await page.waitForLoadState('networkidle');
    // Below the side-by-side width the editor is a panel or a page: the first row opens it.
    const panel = page.getByRole('dialog');
    const scope = size.width === 1024 && (await panel.count()) > 0 ? panel : page.getByRole('main');
    const field = scope.getByRole('combobox', { name: copy.exercises.primary, exact: true });
    const before = (await field.textContent())!;
    await field.click();
    const list = page.getByRole('listbox', { name: copy.exercises.primary, exact: true });
    await expect(list).toBeFocused();
    const chosen = list.getByRole('option', { selected: true });
    await expect(chosen).toBeInViewport();
    const box = (await chosen.boundingBox())!;
    // Nothing lies over it: no scroller or layer cuts the list.
    const hit = await page.evaluate<boolean>(
      `document.elementFromPoint(${box.x + box.width / 2}, ${box.y + box.height / 2})?.closest('[role="option"]')?.getAttribute('aria-selected') === 'true'`,
    );
    expect(hit, 'the chosen option is on top').toBe(true);
    if (size.width < 600) {
      // The sheet: 12 px from the screen's edges.
      const sheet = page.getByRole('dialog', { name: copy.exercises.primary });
      const frame = (await sheet.locator(':scope > [data-component="SbSurface"]').boundingBox())!;
      expect(Math.round(frame.x)).toBe(12);
      expect(Math.round(frame.y)).toBe(12);
      expect(Math.round(frame.x + frame.width)).toBe(size.width - 12);
    } else {
      // The popover: just under (or over) the field.
      const at = (await field.boundingBox())!;
      const pop = (await page.locator('[data-part="popover"]').boundingBox())!;
      const gap = pop.y >= at.y ? pop.y - (at.y + at.height) : at.y - (pop.y + pop.height);
      expect(Math.round(gap)).toBe(4);
    }
    await page.keyboard.press('ArrowDown');
    await page.keyboard.press('Enter');
    await expect(list).toHaveCount(0);
    await expect(field).toBeFocused();
    const after = (await field.textContent())!;
    expect(after).not.toBe(before);
    // Put back without saving: Escape leaves it as it was.
    await field.click();
    await page.keyboard.press('Escape');
    await expect(list).toHaveCount(0);
    await context.close();
  });
}

/** The set editor of the first set of the session logged above. */
async function openSet(page: Page) {
  await page.goto(sessionPath);
  await page.waitForLoadState('networkidle');
  await page.getByRole('main').locator('[data-row]').first().click();
}

for (const size of [
  { width: 1280, height: 800 },
  { width: 1024, height: 1366 },
  { width: 390, height: 844 },
]) {
  test(`at ${size.width} × ${size.height} the set editor's SAVE is in reach`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    await openSet(page);
    // Something to save, so SAVE takes a click (not saved: the context goes).
    await page.getByRole('button', { name: copy.session.raiseWeight, exact: true }).click();
    const save = page.getByRole('button', { name: copy.save, exact: true });
    await page.evaluate(TO_THE_END);
    await expect(save).toBeInViewport({ ratio: 1 });
    await save.click({ trial: true });
    await context.close();
  });
}

for (const size of [
  { width: 908, height: 1000 },
  { width: 1024, height: 1366 },
]) {
  test(`at ${size.width} × ${size.height} the session page keeps its two columns`, async () => {
    const context = await signedIn(size);
    const page = await context.newPage();
    await page.goto('/session');
    const columns = page.locator('[data-layout="columns"] > *');
    await expect(columns).toHaveCount(2);
    const [list, form] = [(await columns.nth(0).boundingBox())!, (await columns.nth(1).boundingBox())!];
    expect(form.x, 'the form is beside the list').toBeGreaterThanOrEqual(list.x + list.width);
    expect(Math.abs(form.y - list.y), 'both start on one line').toBeLessThan(1);
    expect(form.x + form.width, 'the form leaves the window').toBeLessThanOrEqual(size.width);
    await context.close();
  });
}

test('the set editor is a panel at 908 px, and beside the list at 1024 px', async () => {
  const narrow = await signedIn({ width: 908, height: 1000 });
  const page = await narrow.newPage();
  await openSet(page);
  const panel = page.getByRole('dialog');
  await expect(panel.getByRole('button', { name: copy.save, exact: true })).toBeInViewport({ ratio: 1 });
  // From the right (the dialog is the window; its surface is the panel).
  const box = (await panel.locator(':scope > [data-component="SbSurface"]').boundingBox())!;
  expect(box.x + box.width).toBe(908);
  expect(box.x).toBeGreaterThan(0);
  await page.keyboard.press('Escape');
  await expect(panel).toHaveCount(0);
  await narrow.close();

  const beside = await signedIn({ width: 1024, height: 1366 });
  const wider = await beside.newPage();
  await openSet(wider);
  await expect(wider.getByRole('button', { name: copy.save, exact: true })).toBeInViewport({ ratio: 1 });
  await expect(wider.getByRole('dialog')).toHaveCount(0);
  await beside.close();
});

// Phones upright and on their side, a phone with its keyboard or a browser's bars taking half the height, and wide
// windows (the foot banner over the sticky form card, re-review R3).
for (const size of [
  { width: 390, height: 844 },
  { width: 390, height: 620 },
  { width: 390, height: 420 },
  { width: 844, height: 390 },
  { width: 667, height: 375 },
  // As tall as it takes for the list and the form to have just over 27rem, where they stop scrolling as one.
  { width: 390, height: 'threshold' as const },
  { width: 1280, height: 800 },
  // The narrowest wide width at the wide sizes' shortest height.
  { width: 908, height: 800 },
]) {
  test(`at ${size.width} × ${size.height} the offline banner leaves LOG SET whole, on one scroll, and moves no control`, async () => {
    const height = size.height === 'threshold' ? 844 : size.height;
    const context = await signedIn({ width: size.width, height });
    // A set logged now: its rest runs, with the line that asks for a tap, the page's tallest.
    const logged = await context.request.post('/api/v1/records', {
      data: {
        records: [
          {
            id: randomBytes(16).toString('hex'),
            kind: 'set',
            hidden: false,
            base_change_no: 0,
            data: { session_id: running.sessionId, exercise_id: running.exerciseId, set_no: 2, weight_g: 10_000, reps: 8, logged_at_ms: Date.now() },
          },
        ],
      },
    });
    expect(logged.ok(), await logged.text()).toBe(true);
    const page = await context.newPage();
    await page.goto('/session');
    const logName = new RegExp(`^${copy.session.logSet(0).replace('0', '\\d+')}$`);
    const log = page.getByRole('button', { name: logName });
    await expect(log).toBeVisible();
    await expect(page.getByRole('timer')).toBeVisible();
    await page.waitForLoadState('networkidle');
    // What the list and the form share: the box around their scroller.
    const room = page.locator('[data-layout="stacked"] > :first-child');
    if (size.height === 'threshold') {
      // The banner comes inside this room, so the room is the same with it or without.
      const just = 27 * 16 + 4;
      const taller = just - (await room.boundingBox())!.height;
      await page.setViewportSize({ width: size.width, height: Math.round(height + taller) });
      await expect.poll(async () => Math.abs((await room.boundingBox())!.height - just)).toBeLessThan(2);
    }
    const reps = page.locator('[data-component="SbStepper"]').filter({
      has: page.getByRole('spinbutton', { name: copy.session.reps, exact: true }),
    });
    const repsBefore = (await reps.boundingBox())!;
    const logBefore = (await log.boundingBox())!;
    await page.route('**/api/**', (route) => route.abort());
    // The app asks again when the tab shows: with no answer the banner comes.
    await page.evaluate(`document.dispatchEvent(new Event('visibilitychange'))`);
    const banner = page.getByRole('alert');
    await expect(banner).toBeVisible();
    // Nothing under a finger moves when it comes (the UX review of wave A, re-review R2).
    expect(Math.abs((await reps.boundingBox())!.y - repsBefore.y), 'REPS moved when the banner came').toBeLessThanOrEqual(0.5);
    expect(Math.abs((await log.boundingBox())!.y - logBefore.y), 'LOG SET moved when the banner came').toBeLessThanOrEqual(0.5);
    if (size.height === 'threshold') {
      expect(Math.abs((await room.boundingBox())!.height - 27 * 16 - 4)).toBeLessThan(2);
    }
    await expect(log).toBeInViewport({ ratio: 1 });
    const button = (await log.boundingBox())!;
    const hit = await page.evaluate<string>(
      `document.elementFromPoint(${button.x + button.width / 2}, ${button.y + button.height / 2})?.closest('button')?.textContent ?? ''`,
    );
    expect(hit, 'LOG SET is covered').toMatch(logName);
    // LOG SET is clear of the banner, above or below it.
    const shown = (await banner.boundingBox())!;
    const clear = button.y + button.height <= shown.y || button.y >= shown.y + shown.height;
    expect(clear, 'LOG SET reaches the banner').toBe(true);
    const scrollers = await page.evaluate<string[]>(SCROLLERS);
    expect(scrollers.filter((s) => s.startsWith('the document'))).toEqual([]);
    expect(scrollers.length, scrollers.join(', ')).toBeLessThanOrEqual(1);
    await log.click({ trial: true });
    const { outputDir } = test.info().project;
    await page.screenshot({ path: `${outputDir}/screens/layout/offline-${size.width}x${size.height}.png` });
    await context.close();
  });
}
