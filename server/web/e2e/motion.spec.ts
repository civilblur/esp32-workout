/**
 * The motion spec, with motion on, after the walk and on its server (the walk itself runs with reduced motion). It
 * checks what the motion promises (DESIGN-LANGUAGE "Motion"): it plays when a page appears, ends where the walk's
 * frames are, moves no layout, cuts nothing off (also when data comes late), loops nothing while idle, never plays
 * again on a later render, and a closing layer gives input back at once. With reduced motion nothing moves. Every word
 * it looks for comes from the copy table. What moved is recorded from the browser's own events, not sampled.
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
  'clip-path',
  'background-size',
  'color',
  'visibility',
  '--sb-readout-count',
  'outline-offset',
  'outline-color',
  'background-color',
];

/** What a page recorded of its motion since it loaded or since `reset`. */
interface Motion {
  /** The components that got `data-entering`. */
  entering: string[];
  /** The CSS animations that started, ended or were cut off (with where). */
  started: string[];
  ended: string[];
  cancelled: string[];
  /** The transitions that ran: `property@part`. */
  transitions: string[];
}

/**
 * Records the motion from the page's first script on, from the browser's own events: the browser dispatches an
 * animation's start and end even when one frame skips past all of it, so a slow machine cannot hide one. Mutations note
 * each part that enters.
 */
const RECORDER = `(() => {
  const fresh = () => ({ entering: [], started: [], ended: [], cancelled: [], transitions: [] });
  window.__motion = fresh();
  window.__motionReset = () => { window.__motion = fresh(); };
  const where = (e) => e.target.closest?.('[data-component]')?.getAttribute('data-component') ?? '';
  document.addEventListener('animationstart', (e) => window.__motion.started.push(e.animationName), true);
  document.addEventListener('animationend', (e) => window.__motion.ended.push(e.animationName), true);
  document.addEventListener('animationcancel', (e) => window.__motion.cancelled.push(e.animationName + ' in ' + where(e)), true);
  document.addEventListener('transitionrun', (e) =>
    window.__motion.transitions.push(e.propertyName + '@' + (e.target.getAttribute?.('data-part') ?? '')), true);
  new MutationObserver((records) => {
    for (const record of records) {
      const elements = record.type === 'attributes' ? [record.target]
        : [...record.addedNodes].filter((n) => n.nodeType === 1).flatMap((n) => [n, ...n.querySelectorAll('[data-entering]')]);
      for (const element of elements) {
        if (element.hasAttribute('data-entering')) window.__motion.entering.push(element.getAttribute('data-component'));
      }
    }
  }).observe(document, { subtree: true, childList: true, attributes: true, attributeFilter: ['data-entering'] });
})()`;

const recorded = (on: Page = page) => on.evaluate<Motion>('window.__motion');
const reset = (on: Page = page) => on.evaluate('window.__motionReset()');

/** The properties the recorded animations' keyframes and transitions change, from the page's own style sheets. */
const movedProperties = (motion: Motion, on: Page = page) =>
  on.evaluate<string[]>(`(() => {
    const names = new Set(${JSON.stringify(motion.started)});
    const moved = new Set(${JSON.stringify(motion.transitions.map((t) => t.split('@')[0]))});
    const walk = (rules) => {
      for (const rule of rules) {
        if (rule instanceof CSSKeyframesRule) {
          if (names.has(rule.name)) for (const frame of rule.cssRules) for (let i = 0; i < frame.style.length; i++) moved.add(frame.style[i]);
        } else if (rule.cssRules) walk(rule.cssRules);
      }
    };
    for (const sheet of document.styleSheets) walk(sheet.cssRules);
    return [...moved];
  })()`);

/** It moved, only paint moved (no layout shift), every animation that started ran to its end, and none was cut off. */
async function expectCleanMotion(motion: Motion, on: Page = page) {
  const moved = await movedProperties(motion, on);
  expect(moved.length, 'something moved').toBeGreaterThan(0);
  expect(moved.filter((property) => !PAINT_ONLY.includes(property))).toEqual([]);
  expect(motion.cancelled, 'animations cut off').toEqual([]);
  expect([...motion.ended].sort()).toEqual([...motion.started].sort());
}

test.beforeAll(async ({ browser }, info) => {
  phone = info.project.name.startsWith('phone');
  context = await browser.newContext(info.project.use);
  await context.addInitScript(RECORDER);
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

const heading = (name: string, on: Page = page) => on.getByRole('heading', { level: 1, name, exact: true });
const navLink = (name: string, on: Page = page) =>
  on.getByRole('navigation', { name: copy.nav.main }).getByRole('link', { name, exact: true });

/** The entrances are over: no part is entering and no animation runs. */
async function settled(on: Page = page) {
  await expect(on.locator('[data-entering]')).toHaveCount(0);
  await expect.poll(() => on.evaluate('document.getAnimations().length')).toBe(0);
}

/** The computed `property` of every element `selector` finds, each once. */
const computed = (selector: string, property: string, pseudo = '') =>
  page.evaluate<string[]>(
    `[...new Set(Array.from(document.querySelectorAll(${JSON.stringify(selector)}), (e) => getComputedStyle(e, ${JSON.stringify(pseudo || null)}).getPropertyValue(${JSON.stringify(property)})))]`,
  );

async function openSettings(on: Page = page) {
  if (phone) {
    await navLink(copy.nav.more, on).click();
    await on.getByRole('main').getByRole('link', { name: copy.nav.settings, exact: true }).click();
  } else {
    await navLink(copy.nav.settings, on).click();
  }
  await expect(heading(copy.nav.settings, on)).toBeVisible();
}

test('the dashboard enters once: staggered sections, drawn lines and a wave, then all at rest', async () => {
  await page.goto('/');
  await expect(heading(copy.dashboard.title)).toBeVisible();
  await settled();
  // It moved: the page entered, its sections and lines came in, the map filled, the scan line ran once.
  const motion = await recorded();
  expect(motion.entering).toEqual(expect.arrayContaining(['SbPage', 'SbHeatMap']));
  expect(motion.started).toEqual(expect.arrayContaining(['sb-enter', 'sb-draw-x', 'sb-fade-in', 'sb-scan']));
  await expectCleanMotion(motion);

  await shot('dashboard');
  // At rest, every section is where the reduced-motion walk has it.
  expect(await computed('[data-component="SbPage"] [data-part="column"] > *', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbPage"] [data-part="column"] > *', 'transform')).toEqual(['none']);
  expect(await computed('[data-component="SbHeatMap"] [data-state]', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbDivider"], [data-component="SbPage"] > *', 'transform')).toEqual(['none']);
  // THIS WEEK does not count: a count from 0 would show a false figure beside its line.
  const week = page.getByRole('region', { name: copy.dashboard.thisWeek, exact: true });
  await expect(week.locator('[data-part="count"]')).toHaveCount(0);

  // Nothing loops while idle, and a later render (the replica's exchange when the tab shows again) plays nothing.
  await reset();
  await page.waitForTimeout(1_000);
  await page.evaluate(`document.dispatchEvent(new Event('visibilitychange'))`);
  await page.waitForTimeout(300);
  expect(await recorded()).toEqual({ entering: [], started: [], ended: [], cancelled: [], transitions: [] });
});

test('stats: the lines draw, the bars grow, the figures count, and all end at rest', async () => {
  await reset();
  await navLink(copy.nav.stats).click();
  await expect(heading(copy.nav.stats)).toBeVisible();
  await expect(page.locator('[data-component="SbPointChart"]').first()).toBeVisible();
  await settled();
  const motion = await recorded();
  expect(motion.entering).toEqual(expect.arrayContaining(['SbPage', 'SbPointChart', 'SbBars']));
  expect(motion.started).toEqual(expect.arrayContaining(['sb-enter', 'sb-reveal-x', 'sb-draw-y', 'sb-count']));
  await expectCleanMotion(motion);

  await shot('stats');
  expect(await computed('[data-component="SbPointChart"] :is([data-part="line"], [data-part="area"])', 'clip-path')).toEqual([
    'none',
  ]);
  expect(await computed('[data-component="SbPointChart"] circle', 'opacity')).toEqual(['1']);
  expect(await computed('[data-component="SbBars"] [data-key]', 'transform')).toEqual(['none']);
  // The consistency figures counted; at rest each shows its own figure, not the counter.
  await expect(page.locator('[data-part="count"]')).toHaveCount(3);
  expect(await computed('[data-part="count"]', 'visibility', '::after')).toEqual(['hidden']);
  expect(await computed('[data-part="count"] [data-part="figure"]', 'color')).not.toContain('rgba(0, 0, 0, 0)');
});

// Each stats answer comes this late, and the series come after the list: the sections land near the page's entrance's
// end (about 400 ms), or well after it.
for (const delay of [200, 500]) {
  test(`stats answers ${delay} ms late: a section that comes then plays its whole entrance or none, never a cut one`, async () => {
    const late = await context.newPage();
    late.on('pageerror', (error) => pageErrors.push(error.message));
    // As from a slow server.
    await late.route('**/api/v1/stats/**', async (route) => {
      await new Promise((resolve) => setTimeout(resolve, delay));
      await route.continue();
    });
    await late.goto('/stats');
    await expect(late.locator('[data-component="SbPointChart"]').first()).toBeVisible();
    await settled(late);
    await expectCleanMotion(await recorded(late), late);
    await late.close();
  });
}

test("the menu's marker slides onto the item opened", async () => {
  await reset();
  await navLink(copy.nav.routines).click();
  await expect(heading(copy.nav.routines)).toBeVisible();
  const list = page.getByRole('navigation', { name: copy.nav.main });
  const marker = list.locator('[data-part="marker"]');
  const current = list.locator('[aria-current="page"]');
  await expect(marker).toBeVisible();
  await settled();
  expect((await recorded()).transitions).toContain('transform@marker');
  const [mark, item] = [(await marker.boundingBox())!, (await current.boundingBox())!];
  if (phone) {
    // Along the tab bar's top: the tab's width, over its line.
    expect([mark.x, mark.width]).toEqual([item.x, item.width]);
    expect(mark.height).toBe(2);
  } else {
    // Down the side menu: the item's whole box, its fill and its line. To the pixel: the marker is placed by whole
    // offsets, and the session pill over the items (a long routine name wraps in it) can leave them between two.
    for (const side of ['x', 'y', 'width', 'height'] as const) {
      expect(Math.abs(mark[side] - item[side]), side).toBeLessThanOrEqual(0.5);
    }
  }
});

test('a layer comes in and leaves over the page, and the page takes input as soon as it closes', async () => {
  await openSettings();
  await settled();
  const pair = page.getByRole('button', { name: copy.settings.pair, exact: true });
  await reset();
  await pair.click();
  const dialog = page.getByRole('dialog');
  await expect(dialog).toBeVisible();
  await settled();
  // The scrim faded and the opaque box grew in; a full-screen layer was there at once and its body came in.
  const motion = await recorded();
  expect(motion.started).toEqual(expect.arrayContaining(phone ? ['sb-enter'] : ['sb-scrim-in', 'sb-layer-in']));
  await expectCleanMotion(motion);
  expect(await computed('dialog[open]', 'opacity')).toEqual(['1']);
  expect(await computed('dialog[open] > *', 'transform')).toEqual(['none']);
  await shot('layer');

  const box = (await pair.boundingBox())!;
  await page.keyboard.press('Escape');
  // At once: closed, the focus back on its button, and the page under it takes the pointer. A windowed layer's scrim
  // fades out over the page as a closed copy, the dialog alone; a full-screen layer goes at once, with no copy.
  const leaving = await page.evaluate<{
    leaving: boolean;
    body: boolean;
    open: boolean;
    parts: number;
    animations: string[];
    focus: string;
    under: string;
  }>(`(() => {
    const dialog = document.querySelector('dialog');
    const under = document.elementFromPoint(${box.x + box.width / 2}, ${box.y + box.height / 2});
    return {
      leaving: dialog?.hasAttribute('data-leaving') ?? false,
      body: dialog?.parentElement === document.body,
      open: dialog?.open ?? false,
      parts: dialog?.childElementCount ?? 0,
      animations: dialog?.getAnimations().map((a) => a.animationName) ?? [],
      focus: document.activeElement?.textContent ?? '',
      under: under?.closest('button')?.textContent ?? '',
    };
  })()`);
  expect(leaving).toEqual({
    leaving: !phone,
    body: !phone,
    open: false,
    parts: 0,
    animations: phone ? [] : ['sb-scrim-out'],
    focus: copy.settings.pair,
    under: copy.settings.pair,
  });
  await expect(page.getByRole('dialog')).toHaveCount(0);
  await expect(page.locator('dialog')).toHaveCount(0);
  await expect(pair).toBeFocused();
});

test('with reduced motion nothing moves: no entrance, no draw, no marker, no scan line, no fading copy', async ({
  browser,
}, info) => {
  const still = await browser.newContext({ ...info.project.use, reducedMotion: 'reduce' });
  await still.addInitScript(RECORDER);
  const login = await still.request.post('/api/v1/login', {
    data: { username: 'e2e', password: process.env.E2E_PASSWORD },
  });
  expect(login.status()).toBe(200);
  const quiet = await still.newPage();
  await quiet.goto('/');
  await expect(heading(copy.dashboard.title, quiet)).toBeVisible();
  await expect(quiet.locator('[data-component="SbHeatMap"]')).toBeVisible();
  await navLink(copy.nav.stats, quiet).click();
  await expect(quiet.locator('[data-component="SbPointChart"]').first()).toBeVisible();
  await openSettings(quiet);
  await quiet.getByRole('button', { name: copy.settings.pair, exact: true }).click();
  await expect(quiet.getByRole('dialog')).toBeVisible();
  await quiet.keyboard.press('Escape');
  expect(await quiet.evaluate<number>(`document.querySelectorAll('dialog').length`)).toBe(0);
  await expect(quiet.getByRole('dialog')).toHaveCount(0);

  const motion = await recorded(quiet);
  expect(motion.entering).toEqual([]);
  expect(motion.started).toEqual([]);
  // A pressed or hovered control's tint fades its colour (as before any motion); nothing else changes over time.
  expect(motion.transitions.filter((t) => !t.startsWith('background-color@'))).toEqual([]);
  expect(
    await quiet.evaluate<number>(`document.getAnimations().filter((a) => a.transitionProperty !== 'background-color').length`),
  ).toBe(0);
  await expect(quiet.locator('[data-part="marker"]:visible')).toHaveCount(0);
  await expect(quiet.locator('[data-part="scan"]')).toHaveCount(0);
  await still.close();
});
