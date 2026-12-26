/**
 * The layout spec, after the motion spec on the desktop walk's server (its seeded weeks give Stats something to scroll).
 * In its own Chromium with real scrollbars (the default headless one hides them, and a 15 px scrollbar is what these
 * checks are about), at the tablet and desktop sizes as well as the walk's two:
 * - one scroll per page (RESPONSIVE.md): the document never scrolls, and at most one element does;
 * - the width never switches back and forth just over a threshold (908 and 604 px);
 * - an editor's SAVE stays in view, and takes a click, however far the editor is scrolled;
 * - on a tablet (900 to 1279 px) the menu rail's menu opens and closes, and an editor is in view beside or over its
 *   list.
 *
 * The page's own code is run as strings: the e2e files are typed for Node, without the DOM's names.
 */
import { chromium, expect, test, type Browser, type BrowserContext } from '@playwright/test';

import type { ChangesPage, PulledRecord } from '../src/api/types';
import { copy } from '../src/app/copy';
import { sbMessagesEn } from '../src/ds/locales/en';

test.describe.configure({ mode: 'serial' });

let browser: Browser;
let paths: string[] = [];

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
  await context.close();
  paths = [
    '/',
    '/stats',
    '/routines',
    `/routines/${shown('routine').id}`,
    '/exercises',
    `/exercises/${shown('exercise').id}`,
    '/equipment',
    '/settings',
  ];
});

test.afterAll(async () => {
  await browser?.close();
});

/**
 * Every element that scrolls up and down now (overflow auto or scroll, more content than room), and the document. One
 * inside an open layer (an editor panel over its list) is marked `layer`: the layer is a scroll of its own over the page.
 */
const SCROLLERS = `(() => {
  const found = [];
  const root = document.scrollingElement;
  if (root.scrollHeight > root.clientHeight) found.push('the document ' + root.scrollHeight + '/' + root.clientHeight);
  for (const element of document.querySelectorAll('body *')) {
    const overflow = getComputedStyle(element).overflowY;
    if ((overflow === 'auto' || overflow === 'scroll') && element.clientHeight > 0 && element.scrollHeight > element.clientHeight + 1) {
      const where = element.closest('[data-component]')?.getAttribute('data-component') ?? element.tagName;
      const layer = element.closest('dialog[open]') ? 'layer ' : '';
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
      // One for the page, and one for a layer over it.
      const layer = scrollers.filter((s) => s.startsWith('layer '));
      const own = scrollers.filter((s) => !s.startsWith('layer '));
      expect(own.length, `${path}: ${own.join(', ')}`).toBeLessThanOrEqual(1);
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
      await page.evaluate(`(() => {
        const scroller = document.querySelector('main [data-component="SbScroll"]');
        scroller.scrollTop = scroller.scrollHeight;
      })()`);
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
        await page.evaluate(`(() => {
          const scroller = document.querySelector('main [data-component="SbScroll"]');
          scroller.scrollTop = scroller.scrollHeight;
        })()`);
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
    await page.evaluate(`(() => {
      const scroller = document.querySelector('main [data-component="SbScroll"]');
      scroller.scrollTop = scroller.scrollHeight;
    })()`);
    await fields.nth(1).focus();
    await page.evaluate(`(() => {
      const scroller = document.querySelector('main [data-component="SbScroll"]');
      scroller.scrollTop = scroller.scrollHeight;
    })()`);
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
