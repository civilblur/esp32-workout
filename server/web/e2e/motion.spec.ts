/**
 * The motion spec, with motion on, after the walk and on its server (the walk itself runs with reduced motion). It
 * checks what the motion promises (DESIGN-LANGUAGE "Motion"): it plays when a page appears, ends where the walk's
 * frames are, moves no layout, cuts nothing off (also when data comes late), loops nothing while idle, never plays
 * again on a later render, and a closing layer gives input back at once. With reduced motion nothing moves. Every word
 * it looks for comes from the copy table. What moved is recorded from the browser's own events, not sampled.
 *
 * The page's own code is run as strings, in the browser.
 */
import { randomBytes } from 'node:crypto';

import { expect, test, type BrowserContext, type Locator, type Page } from '@playwright/test';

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
  /** The Web Animations a part played itself (`Element.animate`): `graphic:property,…`, and the ones that ended or
   * were cut off (by their graphic). */
  scripted: string[];
  scriptedEnded: string[];
  scriptedCancelled: string[];
}

/**
 * Records the motion from the page's first script on, from the browser's own events: the browser dispatches an
 * animation's start and end even when one frame skips past all of it, so a slow machine cannot hide one. Mutations note
 * each part that enters.
 */
const RECORDER = `(() => {
  const fresh = () => ({ entering: [], started: [], ended: [], cancelled: [], transitions: [], scripted: [],
    scriptedEnded: [], scriptedCancelled: [] });
  window.__motion = fresh();
  // Each reset starts a new generation: a late finish or cancel of an animation started before it is not counted.
  let generation = 0;
  window.__motionReset = () => { window.__motion = fresh(); generation += 1; };
  // Each plate animation's element and first keyframe, for the retarget check (kept apart: elements don't serialize).
  window.__motionFirsts = [];
  // A part that plays its own motion (the dumbbell's plates) calls Element.animate: each call is noted with the
  // properties it moves. With window.__motionHold set, a new animation is held that far in (after the part has timed
  // it), so a frame in the middle of the motion can be looked at; __motionRelease plays them on.
  const animate = Element.prototype.animate;
  const held = [];
  Element.prototype.animate = function (keyframes, options) {
    const animation = animate.call(this, keyframes, options);
    const graphic = this.closest('[data-graphic]')?.getAttribute('data-graphic') ?? '';
    const frames = Array.isArray(keyframes) ? keyframes : [keyframes];
    const moved = [...new Set(frames.flatMap((frame) => Object.keys(frame)))]
      .filter((key) => !['offset', 'easing', 'composite'].includes(key)).sort();
    window.__motion.scripted.push(graphic + ':' + moved.join(','));
    const born = generation;
    animation.addEventListener('finish', () => born === generation && window.__motion.scriptedEnded.push(graphic));
    animation.addEventListener('cancel', () => born === generation && window.__motion.scriptedCancelled.push(graphic));
    if (this.hasAttribute('data-plate')) window.__motionFirsts.push({ element: this, frame: frames[0] });
    if (window.__motionHold !== undefined) {
      const at = window.__motionHold;
      queueMicrotask(() => {
        animation.pause();
        animation.currentTime = at;
        held.push(animation);
      });
    }
    return animation;
  };
  window.__motionRelease = () => {
    window.__motionHold = undefined;
    // One held past its end finishes there (play would start it again from the beginning).
    for (const animation of held.splice(0)) {
      if (animation.playState !== 'paused') continue;
      if (animation.currentTime >= animation.effect.getComputedTiming().endTime) animation.finish();
      else animation.play();
    }
  };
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
/** Nothing moved. */
const STILL: Motion = {
  entering: [],
  started: [],
  ended: [],
  cancelled: [],
  transitions: [],
  scripted: [],
  scriptedEnded: [],
  scriptedCancelled: [],
};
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
  expect(await recorded()).toEqual(STILL);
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

/** A session page with a dumbbell exercise selected, and its DUMBBELL LOAD open; its stepper and its drawing. */
async function openDumbbell(on: Page) {
  const changes = (await (await on.context().request.get('/api/v1/changes?since=0&limit=500')).json()) as ChangesPage;
  const live = changes.records.filter((r: PulledRecord) => !r.hidden);
  const dumbbells = new Map(
    live
      .filter((r) => r.kind === 'exercise' && r.data.equipment === 'dumbbell')
      .map((r) => [r.id, r.data.name as string]),
  );
  const items = (r: PulledRecord) => (r.data.items as { exercise_id?: string }[]).map((item) => item.exercise_id);
  const routine = live.find((r) => r.kind === 'routine' && items(r).some((id) => id && dumbbells.has(id)))!;
  const name = dumbbells.get(items(routine).find((id) => id && dumbbells.has(id))!)!;
  await on.goto(`/session?routine=${routine.id}&variant=1`);
  const escaped = name.replaceAll(/[.*+?^${}()|[\]\\]/g, '\\$&');
  await on.getByRole('button', { name: new RegExp(`^${escaped}, `) }).first().click();
  const [load] = copy.session.dumbbell.open('|').split('|');
  await on.getByRole('button', { name: new RegExp(`^${(load ?? '').replaceAll(/[.*+?^${}()|[\]\\]/g, '\\$&')}`) }).click();
  const dialog = on.getByRole('dialog', { name: copy.session.dumbbell.label });
  await expect(dialog).toBeVisible();
  return {
    dialog,
    less: dialog.getByRole('button', { name: copy.session.lowerWeight, exact: true }),
    more: dialog.getByRole('button', { name: copy.session.raiseWeight, exact: true }),
    entered: dialog.getByRole('spinbutton', { name: copy.session.dumbbell.entered, exact: true }),
  };
}

/**
 * The drawing as drawn, in its own units (the view may be wider after a heavier load: it never narrows while shown):
 * each plate, label and shaft part, and the looks they have.
 */
const drawn = (on: Page = page) =>
  on.evaluate<{ plates: string[]; labels: string[]; shaft: string[]; looks: string[] }>(`(() => {
    const svg = document.querySelector('dialog[open] svg[data-graphic="dumbbell"]');
    const at = (e, names) => names.map((name) => e.getAttribute(name)).join(' ');
    const parts = [...svg.querySelectorAll('[data-plate], [data-plate] text, [data-part^="shaft"]')];
    return {
      plates: [...svg.querySelectorAll('[data-plate] rect')].map((r) => at(r, ['x', 'y', 'width', 'height'])).sort(),
      labels: [...svg.querySelectorAll('[data-plate] text')].map((t) => t.textContent + ' ' + at(t, ['x', 'y'])).sort(),
      shaft: [...svg.querySelectorAll('[data-part^="shaft"]')].map((p) => p.getAttribute('d')),
      looks: [...new Set(parts.map((e) => getComputedStyle(e).opacity + ' ' + getComputedStyle(e).transform))],
    };
  })()`);

/** The plates' opacities as drawn now (a frame in the middle of a run has some between 0 and 1). */
const plateOpacities = () =>
  page.evaluate<number[]>(
    `[...document.querySelectorAll('dialog[open] [data-plate]')].map((g) => Number(getComputedStyle(g).opacity))`,
  );

/** Presses a stepper button; with `holdAt`, the run it starts is held that far in. Says whether a plate moved. */
async function press(button: Locator, holdAt?: number) {
  await reset();
  if (holdAt !== undefined) await page.evaluate(`window.__motionHold = ${holdAt}`);
  await button.click();
  await page.evaluate('new Promise(requestAnimationFrame)');
  return (await recorded()).scripted.length > 0;
}

const release = () => page.evaluate('window.__motionRelease()');

/**
 * Only the drawing played, only paint (transform, opacity), and every animation ended or was cut off by a retarget.
 * An animation's finish event comes a little after it leaves `document.getAnimations()`, so its end is waited for.
 */
async function expectCleanPlates(cut: 'none' | 'some') {
  await expect
    .poll(async () => {
      const { scripted, scriptedEnded, scriptedCancelled } = await recorded();
      return scripted.length - scriptedEnded.length - scriptedCancelled.length;
    })
    .toBe(0);
  const motion = await recorded();
  expect(motion.scripted.length, 'the plates moved').toBeGreaterThan(0);
  for (const played of motion.scripted) {
    const [graphic, moved] = played.split(':');
    expect(graphic).toBe('dumbbell');
    expect(moved!.split(',').filter((property) => !PAINT_ONLY.includes(property))).toEqual([]);
  }
  if (cut === 'none') expect(motion.scriptedCancelled).toEqual([]);
  else expect(motion.scriptedCancelled.length).toBeGreaterThan(0);
  expect(motion.scriptedEnded.length + motion.scriptedCancelled.length).toBe(motion.scripted.length);
}

test("the dumbbell's plates slide on and off as ENTERED steps, a tap mid-run starts from what is shown, the end is exact", async () => {
  const { dialog, less, more } = await openDumbbell(page);
  await settled();
  // Down to the lightest load, then up: the first load with a plate slides it on (held in its second half to look).
  while ((await less.getAttribute('aria-disabled')) !== 'true') await less.click();
  await settled();
  let moved = false;
  for (let i = 0; i < 4 && !moved; i++) {
    moved = await press(more, 225);
    if (!moved) await release();
  }
  expect(moved, 'a heavier load put a plate on').toBe(true);
  const opacities = await plateOpacities();
  expect(opacities.some((o) => o > 0 && o < 1), `a plate half faded in: ${opacities.join(' ')}`).toBe(true);
  await shot('dumbbell-on-mid');
  await release();
  await settled();
  await expectCleanPlates('none');
  expect((await drawn()).looks).toEqual(['1 none']);

  // Heavier again, then a load that takes plates off as well (held in its first half).
  await press(more);
  await settled();
  if ((await more.getAttribute('aria-disabled')) !== 'true') {
    expect(await press(more, 75)).toBe(true);
    await shot('dumbbell-off-mid');
    await release();
    await settled();
    await expectCleanPlates('none');
  }

  // Two taps 50 ms apart, the second in a frame callback (where the page's clock and the animations' agree): the first
  // run is cut off, and each plate the second run moves starts where it was shown at that tap.
  await reset();
  const { made, retargeted } = await page.evaluate<{
    made: number;
    retargeted: { before: number[]; after: number[] }[];
  }>(`new Promise((resolve) => {
    const less = document.querySelector('dialog[open] button[aria-label=${JSON.stringify(copy.session.lowerWeight)}]');
    less.click();
    setTimeout(() => requestAnimationFrame(() => {
      // Where each plate is shown: its place and the shift its animation gives it now, and its opacity.
      const shown = new Map();
      for (const g of document.querySelectorAll('dialog[open] [data-plate]')) {
        const style = getComputedStyle(g);
        const shift = style.transform === 'none' ? 0 : new DOMMatrixReadOnly(style.transform).e;
        shown.set(g, [Number(g.querySelector('rect').getAttribute('x')) + shift, Number(style.opacity)]);
      }
      const from = window.__motionFirsts.length;
      less.click();
      // Where the second run starts each plate it moves: its new place and its first keyframe's shift. React renders a
      // tap's update in a microtask, so the new run's animations are read in the next task.
      setTimeout(() => {
        const made = window.__motionFirsts.slice(from);
        const retargeted = made.flatMap(({ element, frame }) => {
          const before = shown.get(element);
          if (!before || before[1] < 0.02) return []; // not seen at the tap
          const shift = Number(/translateX\\((-?[0-9.e-]+)px\\)/.exec(frame.transform)?.[1] ?? 0);
          return [{ before, after: [Number(element.querySelector('rect').getAttribute('x')) + shift, frame.opacity] }];
        });
        resolve({ made: made.length, retargeted });
      });
    }), 50);
  })`);
  expect(retargeted.length, `plates seen at the second tap moved on (of ${made} plate animations)`).toBeGreaterThan(0);
  for (const { before, after } of retargeted) {
    expect(Math.abs(after[0]! - before[0]!), `place ${before[0]} → ${after[0]}`).toBeLessThanOrEqual(1.5);
    expect(Math.abs(after[1]! - before[1]!), `opacity ${before[1]} → ${after[1]}`).toBeLessThanOrEqual(0.08);
  }
  await shot('dumbbell-retarget-mid');
  await settled();
  await expectCleanPlates('some');

  // At rest the drawing is the one a still layer opened at that weight draws (in its units).
  const end = await drawn();
  expect(end.looks).toEqual(['1 none']);
  await page.keyboard.press('Escape');
  await expect(dialog).toHaveCount(0);
  const [load] = copy.session.dumbbell.open('|').split('|');
  await page.getByRole('button', { name: new RegExp(`^${(load ?? '').replaceAll(/[.*+?^${}()|[\]\\]/g, '\\$&')}`) }).click();
  await expect(dialog).toBeVisible();
  await settled();
  expect(await drawn()).toEqual(end);
  await page.keyboard.press('Escape');
  await expect(dialog).toHaveCount(0);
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

  // The dumbbell's plates change at once: nothing is played, the new load is drawn.
  const { less, more } = await openDumbbell(quiet);
  const before = JSON.stringify(await drawn(quiet));
  let changed = false;
  for (let i = 0; i < 4 && !changed; i++) {
    await ((await more.getAttribute('aria-disabled')) === 'true' ? less : more).click();
    await quiet.evaluate('new Promise(requestAnimationFrame)');
    changed = JSON.stringify(await drawn(quiet)) !== before;
  }
  expect(changed, 'a step changed the plates').toBe(true);
  expect((await drawn(quiet)).looks).toEqual(['1 none']);
  const plates = await quiet.evaluate<number>('document.querySelectorAll("dialog[open] [data-plate]").length');
  expect(plates).toBeGreaterThan(0);
  await quiet.keyboard.press('Escape');

  const motion = await recorded(quiet);
  expect(motion.entering).toEqual([]);
  expect(motion.started).toEqual([]);
  expect(motion.scripted).toEqual([]);
  // A pressed or hovered control's tint fades its colour (as before any motion); nothing else changes over time.
  expect(motion.transitions.filter((t) => !t.startsWith('background-color@'))).toEqual([]);
  expect(
    await quiet.evaluate<number>(`document.getAnimations().filter((a) => a.transitionProperty !== 'background-color').length`),
  ).toBe(0);
  await expect(quiet.locator('[data-part="marker"]:visible')).toHaveCount(0);
  await expect(quiet.locator('[data-part="scan"]')).toHaveCount(0);
  await still.close();
});
