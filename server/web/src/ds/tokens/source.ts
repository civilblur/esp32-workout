// The token source: every value of docs/DESIGN-LANGUAGE.md the web app uses. `npm run tokens` writes tokens.css and
// values.ts from here; neither is edited by hand. Components never import this file.
import type { SbSpacing, SbTextSize } from '../foundation/types';

export type SbTheme = 'dark' | 'light';

export type SbColorRole =
  | 'surface'
  | 'on-surface'
  | 'description'
  | 'outline'
  | 'accent'
  | 'accent-strong'
  | 'accent-container'
  | 'on-accent-container'
  | 'warning'
  | 'disabled'
  | 'scrim';

export type SbGroupKey =
  | 'shoulders'
  | 'traps'
  | 'chest'
  | 'back'
  | 'core'
  | 'glutes'
  | 'forearms'
  | 'calves'
  | 'biceps'
  | 'triceps'
  | 'quads'
  | 'hamstrings';

type GroupHueName = 'blue' | 'orange' | 'violet' | 'yellow' | 'magenta' | 'green';
type SpaceStep = Exclude<SbSpacing, 'none'>;

/** Opaque `#rrggbb`; the scrim is `#rrggbbaa`. */
export const colorSource: Record<SbTheme, Record<SbColorRole, string>> = {
  dark: {
    surface: '#0B1016',
    'on-surface': '#F2F5F7',
    description: '#9A9EA2',
    outline: '#244B54',
    accent: '#5FD4E6',
    'accent-strong': '#5FD4E6',
    'accent-container': '#15282F',
    'on-accent-container': '#5FD4E6',
    warning: '#E6B35F',
    disabled: '#3E4248',
    scrim: '#0B1016CC',
  },
  light: {
    surface: '#FFFFFF',
    'on-surface': '#0A0A0A',
    description: '#676767',
    outline: '#80CEDF',
    accent: '#009DBF',
    'accent-strong': '#00809C',
    'accent-container': '#E0F3F7',
    'on-accent-container': '#00809C',
    warning: '#9A6417',
    disabled: '#C9C9C9',
    scrim: '#FFFFFFCC',
  },
};

export const groupHueSource: Record<SbTheme, Record<GroupHueName, string>> = {
  dark: {
    blue: '#3D9BFF',
    orange: '#FF6F1F',
    violet: '#A58CFF',
    yellow: '#FFBF1A',
    magenta: '#FF4D9A',
    green: '#26D158',
  },
  light: {
    blue: '#0066E6',
    orange: '#E85500',
    violet: '#5B2EE6',
    yellow: '#C98500',
    magenta: '#C8006A',
    green: '#00A832',
  },
};

/** Step 1 is the front-view group of a hue, step 2 its back-view partner. */
export const groupHue: Record<SbGroupKey, { hue: GroupHueName; step: 1 | 2 }> = {
  shoulders: { hue: 'blue', step: 1 },
  traps: { hue: 'blue', step: 2 },
  chest: { hue: 'orange', step: 1 },
  back: { hue: 'orange', step: 2 },
  core: { hue: 'violet', step: 1 },
  glutes: { hue: 'violet', step: 2 },
  forearms: { hue: 'yellow', step: 1 },
  calves: { hue: 'yellow', step: 2 },
  biceps: { hue: 'magenta', step: 1 },
  triceps: { hue: 'magenta', step: 2 },
  quads: { hue: 'green', step: 1 },
  hamstrings: { hue: 'green', step: 2 },
};

/** How far step 2 is mixed toward the theme's text colour. */
const GROUP_STEP_MIX = 0.3;

/** px, written as rem (ruling W4). */
export const textSteps: Record<SbTextSize, number> = {
  xs: 12,
  sm: 14,
  md: 15,
  lg: 18,
  xl: 32,
  '2xl': 40,
  '3xl': 72,
};

/** px (ruling W5). */
export const spaceSteps: Record<SpaceStep, number> = { '2xs': 4, xs: 8, sm: 12, md: 16, lg: 24, xl: 32 };

/** The widest a page and a layer grow (RESPONSIVE.md). */
const widthSteps = { page: '1200px', layer: '26rem', panel: '28rem' };

/**
 * ms. One motion's length (DESIGN-LANGUAGE "Motion": 150–300 ms); `long` is the one-shot scan line's alone, the
 * named exception.
 */
const durationSteps = { short: 150, medium: 300, long: 600 };

/** ms. How far apart the parts of one motion start: a page's sections (`stagger`), a chart's columns (`wave`). */
const delaySteps = { stagger: 40, wave: 6 };

/**
 * Cubic Bézier control points: `enter` slows into place, `exit` speeds away, `move` goes from one place to another
 * (the side menu's marker), `settle` slows into place as the device's plates do (cubic ease-out, `1 − (1 − t)³`: the
 * dumbbell drawing's plates, DESIGN-LANGUAGE "Motion").
 */
type EasingStep = 'enter' | 'exit' | 'move' | 'settle';
const easingSteps: Record<EasingStep, [number, number, number, number]> = {
  enter: [0.2, 0, 0, 1],
  exit: [0.4, 0, 1, 1],
  move: [0.4, 0, 0.2, 1],
  settle: [0.33, 1, 0.68, 1],
};

/** How much `on-surface` the state layer lays over a hovered control: the accent fade's faintest step. */
const HOVER_OPACITY = 0.06;

/** DESIGN-LANGUAGE "Heat map" and WebStats: how much `on-surface` a training day, an empty day and the highlighted
 * bar's band take. */
const chartOpacity: Record<SbTheme, Record<'heat-day' | 'heat-empty' | 'band', number>> = {
  dark: { 'heat-day': 0.5, 'heat-empty': 0.12, band: 0.08 },
  light: { 'heat-day': 0.78, 'heat-empty': 0.08, band: 0.06 },
};

/** ExercisePicture.dc.html: the end pose's fill, the grid and the dashed start pose. */
const pictureOpacity: Record<SbTheme, Record<'picture-fill' | 'picture-grid' | 'picture-ghost', number>> = {
  dark: { 'picture-fill': 0.16, 'picture-grid': 0.1, 'picture-ghost': 0.55 },
  light: { 'picture-fill': 0.14, 'picture-grid': 0.12, 'picture-ghost': 0.5 },
};

const FONT_FAMILY = "'Saira Variable', 'Saira', system-ui, sans-serif";

/** The type roles (ruling W4); each takes the text step of the same name. */
const typeRoles: { role: string; step: SbTextSize; weight: number; leading: number; tracking: string; upper: boolean }[] =
  [
    { role: 'label', step: 'xs', weight: 500, leading: 1.4, tracking: '0.14em', upper: true },
    { role: 'label', step: 'sm', weight: 500, leading: 1.4, tracking: '0.12em', upper: true },
    { role: 'body', step: 'md', weight: 400, leading: 1.4, tracking: '0', upper: false },
    { role: 'title', step: 'lg', weight: 400, leading: 1.4, tracking: '0', upper: false },
    { role: 'headline', step: 'xl', weight: 300, leading: 1.2, tracking: '0.04em', upper: true },
    { role: 'display', step: '2xl', weight: 300, leading: 1.2, tracking: '0', upper: false },
    { role: 'display', step: '3xl', weight: 300, leading: 1.2, tracking: '0', upper: false },
  ];

/** DESIGN-LANGUAGE "Gradients": alpha at a stop, in px so it looks the same on every size. */
const ACCENT_FADE: [number, string][] = [
  [0.32, '0px'],
  [0.24, '24px'],
  [0.16, '64px'],
  [0.1, '120px'],
  [0.06, '200px'],
  [0.06, '100%'],
];
const ACCENT_AREA: [number, string][] = [
  [0.2, '0%'],
  [0, '100%'],
];

const channels = (hex: string): number[] => [1, 3, 5].map((at) => parseInt(hex.slice(at, at + 2), 16));

/** `t` of the way from `a` to `b`, per channel, rounded. */
export function mixHex(a: string, b: string, t: number): string {
  const to = channels(b);
  const mixed = channels(a).map((from, i) => Math.round(from + (to[i]! - from) * t));
  return `#${mixed.map((channel) => channel.toString(16).padStart(2, '0')).join('')}`.toUpperCase();
}

function luminance(hex: string): number {
  const [r, g, b] = channels(hex).map((channel) => {
    const c = channel / 255;
    return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * r! + 0.7152 * g! + 0.0722 * b!;
}

/** WCAG 2.x contrast of two opaque colours. */
export function contrastRatio(fg: string, bg: string): number {
  const [low, high] = [luminance(fg), luminance(bg)].sort((a, b) => a - b);
  return (high! + 0.05) / (low! + 0.05);
}

function groupColors(theme: SbTheme): Record<SbGroupKey, string> {
  const entries = Object.entries(groupHue).map(([key, { hue, step }]) => {
    const base = groupHueSource[theme][hue];
    return [key, step === 1 ? base : mixHex(base, colorSource[theme]['on-surface'], GROUP_STEP_MIX)];
  });
  return Object.fromEntries(entries) as Record<SbGroupKey, string>;
}

const block = (selectors: string[], declarations: string[]): string =>
  `${selectors.join(',\n')} {\n${declarations.map((line) => `  ${line};\n`).join('')}}\n`;

function themeColors(theme: SbTheme): string[] {
  const lines = Object.entries(colorSource[theme]).map(
    ([role, hex]) => `--sb-color-${role}: ${channels(hex).join(' ')}`,
  );
  // Channels cannot carry an alpha, so the scrim's is a token of its own.
  const alpha = parseInt(colorSource[theme].scrim.slice(7, 9), 16) / 255;
  lines.push(`--sb-opacity-scrim: ${Number(alpha.toFixed(3))}`);
  for (const [key, hex] of Object.entries(groupColors(theme))) {
    lines.push(`--sb-color-group-${key}: ${channels(hex).join(' ')}`);
  }
  for (const [name, value] of Object.entries({ ...chartOpacity[theme], ...pictureOpacity[theme] })) {
    lines.push(`--sb-opacity-${name}: ${value}`);
  }
  return lines;
}

function gradient(angle: number, stops: [number, string][]): string {
  const list = stops.map(([alpha, at]) => `rgb(var(--sb-color-accent) / ${alpha}) ${at}`);
  return `linear-gradient(${angle}deg, ${list.join(', ')})`;
}

export function renderTokensCss(): string {
  const scales = [
    ...Object.entries(textSteps).map(([step, px]) => `--sb-text-${step}: ${px / 16}rem`),
    ...Object.entries(spaceSteps).map(([step, px]) => `--sb-space-${step}: ${px}px`),
    ...Object.entries(widthSteps).map(([step, width]) => `--sb-width-${step}: ${width}`),
    ...typeRoles.flatMap(({ role, step, weight, leading, tracking, upper }) => {
      const name = `--sb-type-${role}-${step}`;
      return [
        `${name}-size: var(--sb-text-${step})`,
        `${name}-weight: ${weight}`,
        `${name}-leading: ${leading}`,
        `${name}-tracking: ${tracking}`,
        `${name}-case: ${upper ? 'uppercase' : 'none'}`,
      ];
    }),
    ...Object.entries(durationSteps).map(([step, ms]) => `--sb-duration-${step}: ${ms}ms`),
    ...Object.entries(delaySteps).map(([step, ms]) => `--sb-delay-${step}: ${ms}ms`),
    ...Object.entries(easingSteps).map(([step, points]) => `--sb-easing-${step}: cubic-bezier(${points.join(', ')})`),
    `--sb-opacity-hover: ${HOVER_OPACITY}`,
    // The top of the area under a line, for SVG stops (the CSS gradient token cannot paint a shape).
    `--sb-opacity-area: ${ACCENT_AREA[0]![0]}`,
    `--sb-font-family: ${FONT_FAMILY}`,
  ];
  return [
    '/* Generated from source.ts by `npm run tokens`. Never edit. */\n',
    block([':root'], scales),
    block([':root', '[data-theme="dark"]'], themeColors('dark')),
    block(['[data-theme="light"]'], themeColors('light')),
    // On every theme scope: a var() inside a custom property resolves where the property is declared.
    block(
      [':root', '[data-theme="dark"]', '[data-theme="light"]'],
      [
        `--sb-gradient-accent-fade: ${gradient(135, ACCENT_FADE)}`,
        `--sb-gradient-accent-area: ${gradient(180, ACCENT_AREA)}`,
      ],
    ),
  ].join('\n');
}

export function renderValuesTs(): string {
  const constant = (name: string, type: string, value: unknown) =>
    `export const ${name}: ${type} = ${JSON.stringify(value, null, 2)};\n`;
  return [
    '// Generated from source.ts by `npm run tokens`. Never edit.\n' +
      "import type { SbSpacing, SbTextSize } from '../foundation/types';\n" +
      "import type { SbColorRole, SbGroupKey, SbTheme } from './source';\n",
    constant('colorValues', 'Record<SbTheme, Record<SbColorRole, string>>', colorSource),
    constant('groupColorValues', 'Record<SbTheme, Record<SbGroupKey, string>>', {
      dark: groupColors('dark'),
      light: groupColors('light'),
    }),
    constant('textValues', 'Record<SbTextSize, number>', textSteps),
    constant('spaceValues', "Record<Exclude<SbSpacing, 'none'>, number>", spaceSteps),
    constant('durationValues', "Record<'short' | 'medium' | 'long', number>", durationSteps),
    constant('delayValues', "Record<'stagger' | 'wave', number>", delaySteps),
    constant(
      'easingValues',
      "Record<'enter' | 'exit' | 'move' | 'settle', [number, number, number, number]>",
      easingSteps,
    ),
  ].join('\n');
}
