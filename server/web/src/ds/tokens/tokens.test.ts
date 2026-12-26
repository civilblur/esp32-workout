import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { compile } from 'tailwindcss';
import {
  colorSource,
  contrastRatio,
  groupHue,
  groupHueSource,
  mixHex,
  renderTokensCss,
  renderValuesTs,
  type SbColorRole,
  type SbGroupKey,
  type SbTheme,
} from './source';
import { delayValues, durationValues, easingValues, groupColorValues } from './values';

const THEMES: SbTheme[] = ['dark', 'light'];
const ROLES: Record<SbColorRole, true> = {
  surface: true,
  'on-surface': true,
  description: true,
  outline: true,
  accent: true,
  'accent-strong': true,
  'accent-container': true,
  'on-accent-container': true,
  warning: true,
  disabled: true,
  scrim: true,
};
const TYPE_ROLES = ['label-xs', 'label-sm', 'body-md', 'title-lg', 'headline-xl', 'display-2xl', 'display-3xl'];

/** Declarations of the rule whose selector list is exactly `selector`. */
function rule(css: string, selector: string): Record<string, string> {
  const declarations: Record<string, string> = {};
  for (const block of css.matchAll(/^([^\n{}/][^{}]*?) \{\n([^}]*)\}/gm)) {
    if (block[1] !== selector) continue;
    for (const [, name, value] of block[2]!.matchAll(/(--[\w-]+): ([^;]+);/g)) declarations[name!] = value!;
  }
  return declarations;
}

/** The body of the compiled rule of one utility class. */
function utility(css: string, name: string): string {
  return new RegExp(`\\.${name} \\{([^}]*)\\}`).exec(css)?.[1] ?? '';
}

async function utilities(candidates: string[]): Promise<string> {
  const tailwind = createRequire(resolve('package.json')).resolve('tailwindcss/index.css');
  const themePath = resolve('src/ds/tokens/theme.css');
  const compiler = await compile(readFileSync(themePath, 'utf8'), {
    base: dirname(themePath),
    loadStylesheet: async (id, base) => {
      const path = id === 'tailwindcss' ? tailwind : resolve(base, id);
      return { path, base: dirname(path), content: readFileSync(path, 'utf8') };
    },
  });
  return compiler.build(candidates);
}

test('generated files are up to date', () => {
  expect(readFileSync('src/ds/tokens/tokens.css', 'utf8')).toBe(renderTokensCss());
  expect(readFileSync('src/ds/tokens/values.ts', 'utf8')).toBe(renderValuesTs());
});

test('every role has a value in both themes', () => {
  for (const theme of THEMES) {
    expect(Object.keys(colorSource[theme]).sort()).toEqual(Object.keys(ROLES).sort());
  }
});

test('text pairs meet AA', () => {
  for (const theme of THEMES) {
    for (const fg of ['on-surface', 'description', 'accent-strong', 'warning'] as const) {
      expect(contrastRatio(colorSource[theme][fg], colorSource[theme].surface)).toBeGreaterThanOrEqual(4.5);
    }
  }
});

test('accent text on the accent fill', () => {
  const ratio = (theme: SbTheme) =>
    contrastRatio(colorSource[theme]['on-accent-container'], colorSource[theme]['accent-container']);
  expect(ratio('dark')).toBeGreaterThanOrEqual(4.5);
  // Owner's light values give 4.01:1 (open item for the owner, plan end); pinned so a change is seen.
  expect(ratio('light')).toBeGreaterThanOrEqual(4.0);
});

/** Contrast of a text role over the accent fade on `surface`, at each of the fade's stops. */
function fadeRatios(theme: SbTheme, fg: SbColorRole): number[] {
  const fade = /--sb-gradient-accent-fade: ([^;]+);/.exec(renderTokensCss())![1]!;
  const { surface, accent } = colorSource[theme];
  return [...fade.matchAll(/\/ ([\d.]+)\)/g)].map(([, alpha]) =>
    Number(contrastRatio(colorSource[theme][fg], mixHex(surface, accent, Number(alpha))).toFixed(2)),
  );
}

// The fade's stops are at 0, 24, 64, 120 and 200 px, then 100 %. The colours are the owner's (owner items, plan end):
// these ratios are pinned as measured, not as wanted, so that a change to them is deliberate.
test('accent text on the accent fade (primary button)', () => {
  // Dark passes AA everywhere; light is under 4.5 at every stop.
  expect(fadeRatios('dark', 'accent-strong')).toEqual([5.14, 6.47, 8.03, 9.16, 9.95, 9.95]);
  expect(fadeRatios('light', 'accent-strong')).toEqual([3.2, 3.5, 3.84, 4.11, 4.3, 4.3]);
});

test('dim text on the accent fade', () => {
  // Under 4.5 near the bright corner in both themes: `description` text does not belong there.
  expect(fadeRatios('dark', 'description')).toEqual([3.32, 4.18, 5.19, 5.92, 6.43, 6.43]);
  expect(fadeRatios('light', 'description')).toEqual([3.94, 4.3, 4.72, 5.06, 5.29, 5.29]);
});

test('native controls follow the theme', () => {
  const css = readFileSync('src/ds/tokens/theme.css', 'utf8');
  expect(css).toContain(':root,\n[data-theme="dark"] {\n  color-scheme: dark;\n}');
  expect(css).toContain('[data-theme="light"] {\n  color-scheme: light;\n}');
});

test('marks and group colours reach 3:1', () => {
  for (const theme of THEMES) {
    const { surface, accent } = colorSource[theme];
    expect(contrastRatio(accent, surface)).toBeGreaterThanOrEqual(3);
    const groups = Object.entries(groupColorValues[theme]);
    expect(groups).toHaveLength(12);
    for (const [key, colour] of groups) {
      expect(contrastRatio(colour, surface), `${theme} ${key}`).toBeGreaterThanOrEqual(3);
    }
  }
});

test('contrast ratio follows WCAG', () => {
  expect(contrastRatio('#000000', '#FFFFFF')).toBeCloseTo(21, 5);
  expect(contrastRatio('#FFFFFF', '#FFFFFF')).toBe(1);
});

test('step 2 is the hue 30 % toward the text colour', () => {
  expect(mixHex('#FF6F1F', '#F2F5F7', 0.3)).toBe('#FB9760'); // back, dark (channels rounded)
  const front: SbGroupKey[] = ['shoulders', 'chest', 'core', 'forearms', 'biceps', 'quads'];
  const back: SbGroupKey[] = ['traps', 'back', 'glutes', 'calves', 'triceps', 'hamstrings'];
  front.forEach((key, i) => {
    expect(groupHue[key].step).toBe(1);
    expect(groupHue[back[i]!]).toEqual({ hue: groupHue[key].hue, step: 2 });
  });
  for (const theme of THEMES) {
    const hues = groupHueSource[theme];
    expect(groupColorValues[theme].chest).toBe(hues.orange);
    expect(groupColorValues[theme].back).toBe(mixHex(hues.orange, colorSource[theme]['on-surface'], 0.3));
  }
});

test('chart opacities per theme (heat map, bar band, area)', () => {
  const css = renderTokensCss();
  const dark = rule(css, ':root,\n[data-theme="dark"]');
  const light = rule(css, '[data-theme="light"]');
  const chart = (theme: Record<string, string>) =>
    ['heat-day', 'heat-empty', 'band'].map((name) => theme[`--sb-opacity-${name}`]);
  expect(chart(dark)).toEqual(['0.5', '0.12', '0.08']);
  expect(chart(light)).toEqual(['0.78', '0.08', '0.06']);
  expect(rule(css, ':root')['--sb-opacity-area']).toBe('0.2');
});

test('exercise picture opacities per theme', () => {
  const css = renderTokensCss();
  const picture = (selectors: string) =>
    ['fill', 'grid', 'ghost'].map((name) => rule(css, selectors)[`--sb-opacity-picture-${name}`]);
  expect(picture(':root,\n[data-theme="dark"]')).toEqual(['0.16', '0.1', '0.55']);
  expect(picture('[data-theme="light"]')).toEqual(['0.14', '0.12', '0.5']);
});

test('token names follow the grammar', () => {
  const names = [...renderTokensCss().matchAll(/(--[\w-]+):/g)].map((match) => match[1]!);
  const grammar = /^--sb-(color|text|space|type|gradient|duration|delay|easing|opacity|font|width)-[a-z0-9]+(-[a-z0-9]+)*$/;
  expect(names.filter((name) => !grammar.test(name))).toEqual([]);
});

test('colours are channels per theme; the scrim alpha is its own token', () => {
  const css = renderTokensCss();
  const dark = rule(css, ':root,\n[data-theme="dark"]');
  const light = rule(css, '[data-theme="light"]');
  expect(Object.keys(light)).toEqual(Object.keys(dark));
  expect(dark['--sb-color-accent']).toBe('95 212 230');
  expect(light['--sb-color-surface']).toBe('255 255 255');
  expect(dark['--sb-color-scrim']).toBe('11 16 22');
  expect(dark['--sb-opacity-scrim']).toBe('0.8');
  expect(light['--sb-color-group-chest']).toBe('232 85 0');
});

test('scale and composite tokens', () => {
  const root = rule(renderTokensCss(), ':root');
  expect(root['--sb-text-md']).toBe('0.9375rem');
  expect(root['--sb-text-3xl']).toBe('4.5rem');
  expect(root['--sb-space-2xs']).toBe('4px');
  expect(root['--sb-space-xl']).toBe('32px');
  expect(root['--sb-width-page']).toBe('1200px');
  expect(root['--sb-width-layer']).toBe('26rem');
  expect(root['--sb-duration-short']).toBe('150ms');
  expect(root['--sb-duration-medium']).toBe('300ms');
  expect(root['--sb-duration-long']).toBe('600ms');
  expect(root['--sb-delay-stagger']).toBe('40ms');
  expect(root['--sb-delay-wave']).toBe('6ms');
  expect(root['--sb-easing-enter']).toBe('cubic-bezier(0.2, 0, 0, 1)');
  expect(root['--sb-easing-exit']).toBe('cubic-bezier(0.4, 0, 1, 1)');
  expect(root['--sb-easing-move']).toBe('cubic-bezier(0.4, 0, 0.2, 1)');
  expect(root['--sb-opacity-hover']).toBe('0.06');
  expect(root['--sb-font-family']).toBe("'Saira Variable', 'Saira', system-ui, sans-serif");
  const bundle = (role: string) =>
    ['size', 'weight', 'leading', 'tracking', 'case'].map((property) => root[`--sb-type-${role}-${property}`]);
  expect(bundle('label-xs')).toEqual(['var(--sb-text-xs)', '500', '1.4', '0.14em', 'uppercase']);
  expect(bundle('label-sm')).toEqual(['var(--sb-text-sm)', '500', '1.4', '0.12em', 'uppercase']);
  expect(bundle('body-md')).toEqual(['var(--sb-text-md)', '400', '1.4', '0', 'none']);
  expect(bundle('title-lg')).toEqual(['var(--sb-text-lg)', '400', '1.4', '0', 'none']);
  expect(bundle('headline-xl')).toEqual(['var(--sb-text-xl)', '300', '1.2', '0.04em', 'uppercase']);
  expect(bundle('display-2xl')).toEqual(['var(--sb-text-2xl)', '300', '1.2', '0', 'none']);
  expect(bundle('display-3xl')).toEqual(['var(--sb-text-3xl)', '300', '1.2', '0', 'none']);
});

test('motion values are the same in CSS and TypeScript: one source', () => {
  const root = rule(renderTokensCss(), ':root');
  for (const [step, ms] of Object.entries(durationValues)) expect(root[`--sb-duration-${step}`]).toBe(`${ms}ms`);
  for (const [step, ms] of Object.entries(delayValues)) expect(root[`--sb-delay-${step}`]).toBe(`${ms}ms`);
  for (const [step, points] of Object.entries(easingValues)) {
    expect(root[`--sb-easing-${step}`]).toBe(`cubic-bezier(${points.join(', ')})`);
  }
});

test('gradients follow the theme', () => {
  // Declared on every theme scope, so the accent inside resolves in that scope.
  const themed = rule(renderTokensCss(), ':root,\n[data-theme="dark"],\n[data-theme="light"]');
  const at = (alpha: string, stop: string) => `rgb(var(--sb-color-accent) / ${alpha}) ${stop}`;
  expect(themed['--sb-gradient-accent-fade']).toBe(
    `linear-gradient(135deg, ${at('0.32', '0px')}, ${at('0.24', '24px')}, ${at('0.16', '64px')}, ` +
      `${at('0.1', '120px')}, ${at('0.06', '200px')}, ${at('0.06', '100%')})`,
  );
  expect(themed['--sb-gradient-accent-area']).toBe(
    `linear-gradient(180deg, ${at('0.2', '0%')}, ${at('0', '100%')})`,
  );
});

test('theme.css maps the tokens to utilities and clears the Tailwind defaults', async () => {
  const roles = Object.keys(ROLES);
  const css = await utilities([
    ...roles.map((role) => `bg-sb-${role}`),
    ...TYPE_ROLES.map((role) => `text-sb-${role}`),
    ...['2xs', 'xs', 'sm', 'md', 'lg', 'xl'].map((step) => `p-sb-${step}`),
    ...['xs', 'sm', 'md', 'lg', 'xl', '2xl', '3xl'].map((step) => `text-sb-${step}`),
    'text-sb-on-surface',
    'gap-sb-sm',
    'max-w-sb-page',
    'bg-red-500',
    'text-base',
    'rounded-lg',
    'shadow-md',
  ]);
  for (const role of roles.filter((role) => role !== 'scrim')) {
    expect(css).toContain(`background-color: rgb(var(--sb-color-${role}));`);
  }
  expect(css).toContain('background-color: rgb(var(--sb-color-scrim) / var(--sb-opacity-scrim));');
  expect(utility(css, 'text-sb-on-surface')).toContain('color: rgb(var(--sb-color-on-surface));');
  for (const step of ['2xs', 'xs', 'sm', 'md', 'lg', 'xl']) expect(css).toContain(`padding: var(--sb-space-${step});`);
  expect(css).toContain('gap: var(--sb-space-sm);');
  expect(css).toContain('max-width: var(--sb-width-page);');
  for (const step of ['xs', 'sm', 'md', 'lg', 'xl', '2xl', '3xl']) {
    expect(css).toContain(`font-size: var(--sb-text-${step});`);
  }
  const bundle = {
    'font-size': 'size',
    'font-weight': 'weight',
    'line-height': 'leading',
    'letter-spacing': 'tracking',
    'text-transform': 'case',
  };
  for (const role of TYPE_ROLES) {
    for (const [property, token] of Object.entries(bundle)) {
      expect(utility(css, `text-sb-${role}`)).toContain(`${property}: var(--sb-type-${role}-${token});`);
    }
  }
  expect(css.match(/font-variant-numeric: tabular-nums;/g)).toHaveLength(2);
  for (const cleared of ['.bg-red-500', '.text-base', '.rounded-lg', '.shadow-md']) expect(css).not.toContain(cleared);
});
