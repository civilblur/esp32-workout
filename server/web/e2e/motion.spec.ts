/**
 * The motion spec, with motion on, after the walk and on its server (the walk itself runs with reduced motion). It
 * checks what the motion promises (DESIGN-LANGUAGE "Motion"): it plays when a page appears, ends where the walk's
 * frames are, moves no layout, loops nothing while idle, never plays again on a later render, and a closing layer
 * gives input back at once. With reduced motion nothing moves. Every word it looks for comes from the copy table.
 *
 * The page's own code is run as strings: the e2e files are typed for Node, without the DOM's names.
 */
import { randomBytes } from 'node:crypto';

import { expect, test, type BrowserContext, type Page } from '@playwright/test';

import type { ChangesPage, PulledRecord } from '../src/api/types';
import { copy } from '../src/app/copy';

test.describe.configure({ mode: 'serial' });

let context: BrowserContext;
let page: Page;
let phone = false;
const pageErrors: string[] = [];

/**
 * What may move without moving the layout: paint, opacity and transforms (`--sb-readout-count` is the counter's figure,
 * `background-size` a cut surface's line paint, the outline the focus ring's).
 */
const PAINT_ONLY = [
  'opacity',
  'transform',
  'clipPath',
  'backgroundSize',
  'strokeDashoffset',
  'color',
  'visibility',
  '--sb-readout-count',
  'outlineOffset',
  'outlineColor',
  'backgroundColor',
];

/** The properties the running animations and transitions change. */
const animatedProperties = () =>
  page.evaluate<string[]>(`[...new Set(document.getAnimations().flatMap((a) =>
    a.transitionProperty ? [a.transitionProperty.replace(/-([a-z])/g, (_, c) => c.toUpperCase())]
      : a.effect.getKeyframes().flatMap((k) => Object.keys(k))))]
    .filter((p) => !['offset', 'computedOffset', 'easing', 'composite'].includes(p))`);

test.beforeAll(async ({ browser }, info) => {
  phone = info.project.name.startsWith('phone');
  context = await browser.newContext(info.project.use);
  const login = await context.request.post('/api/v1/login', {
    data: { username: 'e2e', password: process.env.E2E_PASSWORD },
  });
  expect(login.status()).toBe(200);
  await seedWeeks();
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
  await context?.close();
});

async function shot(name: string) {
  const { outputDir, name: size } = test.info().project;
  await page.screenshot({ path: `${outputDir}/screens/${size}/${name}.png` });
}

/** Ten weeks of sessions, two a week, so the map, the charts and the bars have something to draw. */
async function seedWeeks() {
  const changes = (await (await context.request.get('/api/v1/changes?since=0&limit=500')).json()) as ChangesPage;
  const routine = changes.records.find((r: PulledRecord) => r.kind === 'routine' && !r.hidden)!;
  const exercise = (routine.data.items as { exercise_id?: string }[]).find((item) => item.exercise_id)!.exercise_id;
  const records = [];
  for (let i = 1; i <= 20; i++) {
    const atMs = Date.now() - i * 3.5 * 86_400_000;
    const at = new Date(atMs);
    const day = [at.getFullYear(), at.getMonth() + 1, at.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
    const id = randomBytes(16).toString('hex');
    records.push(
      { id, kind: 'session', data: { routine_id: routine.id, variant: 1, started_at_ms: atMs, day } },
      {
        id: randomBytes(16).toString('hex'),
        kind: 'set',
        data: { session_id: id, exercise_id: exercise, set_no: 1, weight_g: (60 - i) * 1000, reps: 8, logged_at_ms: atMs },
      },
    );
  }
  const response = await context.request.post('/api/v1/records', {
    data: { records: records.map((r) => ({ ...r, hidden: false, base_change_no: 0 })) },
  });
  expect(response.ok(), await response.text()).toBe(true);
}

const heading = (name: string) => page.getByRole('heading', { level: 1, name, exact: true });
const navLink = (name: string) =>
  page.getByRole('navigation', { name: copy.nav.main }).getByRole('link', { name, exact: true });

/** The entrances are over: no part is entering and no animation runs. */
async function settled() {
  await expect(page.locator('[data-entering]')).toHaveCount(0);
  await expect.poll(() => page.evaluate('document.getAnimations().length')).toBe(0);
}

/** How many animations run now. */
const running = () => page.evaluate<number>(`document.getAnimations().filter((a) => a.playState === 'running').length`);

/** The computed `property` of every element `selector` finds, each once. */
const computed = (selector: string, property: string, pseudo = '') =>
  page.evaluate<string[]>(
    `[...new Set(Array.from(document.querySelectorAll(${JSON.stringify(selector)}), (e) => getComputedStyle(e, ${JSON.stringify(pseudo || null)}).getPropertyValue(${JSON.stringify(property)})))]`,
  );

test('the dashboard enters once: staggered sections, drawn lines and a wave, then all at rest', async () => {
  await page.goto('/');
  await expect(heading(copy.dashboard.title)).toBeVisible();
  // It moves: the page enters, with its parts' own motions.
  await expect(page.locator('[data-component="SbPage"][data-entering]')).toHaveCount(1);
  expect(await page.evaluate<number>('document.getAnimations().length')).toBeGreaterThan(0);
  // Nothing that moves changes the layout: no motion shifts a box (CLS).
  expect((await animatedProperties()).filter((p) => !PAINT_ONLY.includes(p))).toEqual([]);

  await settled();
  await shot('dashboard');
  // At rest, every section is where the reduced-motion walk has it.
  expect(await computed('[data-component="SbPage"] [data-part="column"] > *', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbPage"] [data-part="column"] > *', 'transform')).toEqual(['none']);
  expect(await computed('[data-component="SbHeatMap"] [data-state]', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbDivider"], [data-component="SbPage"] > *', 'transform')).toEqual(['none']);
  // THIS WEEK does not count: a count from 0 would show a false figure beside its line.
  const week = page.getByRole('region', { name: copy.dashboard.thisWeek, exact: true });
  await expect(week.locator('[data-part="count"]')).toHaveCount(0);
  // Nothing loops while idle.
  await page.waitForTimeout(1_000);
  expect(await running()).toBe(0);

  // A later render (the replica's exchange when the tab shows again) plays nothing again.
  await page.evaluate(`document.dispatchEvent(new Event('visibilitychange'))`);
  await page.waitForTimeout(300);
  expect(await page.evaluate<number>('document.getAnimations().length')).toBe(0);
});

test('stats: the lines draw, the bars grow, the figures count, and all end at rest', async () => {
  await navLink(copy.nav.stats).click();
  await expect(heading(copy.nav.stats)).toBeVisible();
  await expect(page.locator('[data-component="SbPointChart"]').first()).toBeVisible();
  expect((await animatedProperties()).filter((p) => !PAINT_ONLY.includes(p))).toEqual([]);
  await settled();
  await shot('stats');
  expect(await computed('[data-component="SbPointChart"] [data-part="line"]', 'stroke-dasharray')).toEqual(['none']);
  expect(await computed('[data-component="SbPointChart"] [data-part="area"]', 'clip-path')).toEqual(['none']);
  expect(await computed('[data-component="SbPointChart"] circle', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbBars"] [data-key]', 'transform')).toEqual(['none']);
  // The consistency figures counted; at rest each shows its own figure, not the counter.
  await expect(page.locator('[data-part="count"]')).toHaveCount(3);
  expect(await computed('[data-part="count"]', 'visibility', '::after')).toEqual(['hidden']);
  expect(await computed('[data-part="count"] [data-part="figure"]', 'color')).not.toContain('rgba(0, 0, 0, 0)');
});

test("the menu's marker slides onto the item opened", async () => {
  await navLink(copy.nav.routines).click();
  await expect(heading(copy.nav.routines)).toBeVisible();
  const list = page.getByRole('navigation', { name: copy.nav.main });
  const marker = list.locator('[data-part="marker"]');
  const current = list.locator('[aria-current="page"]');
  await expect(marker).toBeVisible();
  await settled();
  const [mark, item] = [(await marker.boundingBox())!, (await current.boundingBox())!];
  if (phone) {
    // Along the tab bar's top: the tab's width, over its line.
    expect([mark.x, mark.width]).toEqual([item.x, item.width]);
    expect(mark.height).toBe(2);
  } else {
    // Down the side menu: the item's whole box, its fill and its line.
    expect([mark.x, mark.y, mark.width, mark.height]).toEqual([item.x, item.y, item.width, item.height]);
  }
});

test('a layer comes in and leaves over the page, and the page takes input as soon as it closes', async () => {
  if (phone) {
    await navLink(copy.nav.more).click();
    await page.getByRole('main').getByRole('link', { name: copy.nav.settings, exact: true }).click();
  } else {
    await navLink(copy.nav.settings).click();
  }
  await expect(heading(copy.nav.settings)).toBeVisible();
  await settled();
  const pair = page.getByRole('button', { name: copy.settings.pair, exact: true });
  await pair.click();
  const dialog = page.getByRole('dialog');
  await expect(dialog).toBeVisible();
  await settled();
  expect(await computed('dialog[open]', 'opacity')).toEqual(['1']);
  expect(await computed('dialog[open] > *', 'transform')).toEqual(['none']);
  await shot('layer');

  const box = (await pair.boundingBox())!;
  await page.keyboard.press('Escape');
  // At once, while it fades out: closed, the focus back on its button, and the page under it takes the pointer.
  const leaving = await page.evaluate<{ leaving: boolean; body: boolean; open: boolean; focus: string; under: string }>(`(() => {
    const dialog = document.querySelector('dialog');
    const under = document.elementFromPoint(${box.x + box.width / 2}, ${box.y + box.height / 2});
    return {
      leaving: dialog?.hasAttribute('data-leaving') ?? false,
      body: dialog?.parentElement === document.body,
      open: dialog?.open ?? false,
      focus: document.activeElement?.textContent ?? '',
      under: under?.closest('button')?.textContent ?? '',
    };
  })()`);
  expect(leaving).toEqual({ leaving: true, body: true, open: false, focus: copy.settings.pair, under: copy.settings.pair });
  await expect(page.getByRole('dialog')).toHaveCount(0);
  await expect(page.locator('dialog')).toHaveCount(0);
  await expect(pair).toBeFocused();
});

test('with reduced motion nothing moves', async ({ browser }, info) => {
  const still = await browser.newContext({ ...info.project.use, reducedMotion: 'reduce' });
  const login = await still.request.post('/api/v1/login', {
    data: { username: 'e2e', password: process.env.E2E_PASSWORD },
  });
  expect(login.status()).toBe(200);
  const quiet = await still.newPage();
  await quiet.goto('/');
  await expect(quiet.getByRole('heading', { level: 1, name: copy.dashboard.title, exact: true })).toBeVisible();
  await expect(quiet.locator('[data-component="SbHeatMap"]')).toBeVisible();
  expect(await quiet.evaluate<number>('document.getAnimations().length')).toBe(0);
  await expect(quiet.locator('[data-entering]')).toHaveCount(0);
  await still.close();
});
