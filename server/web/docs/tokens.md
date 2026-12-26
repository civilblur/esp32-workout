# Tokens

Every value comes from `../../../docs/DESIGN-LANGUAGE.md`; nothing is re-picked. Names follow `vocabulary.md`.

## Files (`src/ds/tokens/`)

| File | Holds | Edited |
| --- | --- | --- |
| `source.ts` | The values, the CSS and TypeScript renderers, `mixHex`, `contrastRatio` | by hand |
| `tokens.css` | The `--sb-…` custom properties | never: `npm run tokens` |
| `values.ts` | The same values for TypeScript (charts, tests) | never: `npm run tokens` |
| `theme.css` | The Tailwind mapping, the type utilities, the `html` rule | by hand |
| `tokens.test.ts` | Generated files up to date, names, contrast, the mapping | by hand |

`values.ts` exports `colorValues`, `groupColorValues` (both per theme), `textValues` and `spaceValues` (px),
`durationValues` and `delayValues` (ms) and `easingValues` (Bézier control points). Motion in TypeScript reads these,
so CSS and script move by one source.

## Tiers

| Tier | Here | Used by |
| --- | --- | --- |
| Source | `colorSource`, `groupHueSource`, `groupHue` in `source.ts` | the renderers only |
| Scale | `--sb-text-*`, `--sb-space-*`, `--sb-width-*`, `--sb-duration-*`, `--sb-delay-*`, `--sb-easing-*` | roles, utilities, motion |
| Role | `--sb-color-*`, `--sb-opacity-scrim`, `--sb-opacity-hover`, `--sb-gradient-*`, `--sb-font-family` | components |
| Composite | `--sb-type-{role}-{step}-{size,weight,leading,tracking,case}` | `text-sb-{role}-{step}` |
| Component | `--sb-{component}[-{part}]-{property}` | that component's `.css` only |

## Grammar

`--sb-{category}-{role}[-{variant}][-{state}][-{property}]`.

- Colours are RGB channels: `rgb(var(--sb-color-accent))`, with an alpha `rgb(var(--sb-color-accent) / 0.5)`.
- `--sb-opacity-hover` (0.06 of on-surface, the state layer's hover tint) is not from the mockups or the design
  language: they draw no hover. It takes the accent fade's faintest step.
- `--sb-opacity-heat-day`, `-heat-empty` (DESIGN-LANGUAGE "Heat map") and `-band` (WebStats) are per theme;
  `--sb-opacity-area` is the area gradient's top, for SVG stops.
- `--sb-opacity-picture-fill`, `-grid`, `-ghost` (ExercisePicture mockup) are per theme.
- The scrim has its alpha in a token of its own: `rgb(var(--sb-color-scrim) / var(--sb-opacity-scrim))`.
- A muscle group's colour is `--sb-color-group-{key}`; back-view groups are their hue mixed 30 % toward `on-surface`.

## Utilities

| Token | Utility |
| --- | --- |
| `--sb-color-{role}` | `bg-sb-{role}`, `text-sb-{role}`, `border-sb-{role}`, … |
| `--sb-space-{step}` | `p-sb-{step}`, `gap-sb-{step}`, `m-sb-{step}`, … |
| `--sb-text-{step}` | `text-sb-{step}` (size only) |
| `--sb-width-{page,layer}` | `max-w-sb-page`, `max-w-sb-layer` (1200 px, 26rem) |
| `--sb-type-{role}-{step}-*` | `text-sb-{role}-{step}` (size, weight, leading, tracking, case; `display` is tabular) |

Tailwind's colours, text sizes, radii and shadows are cleared, so `bg-red-500`, `text-base`, `rounded-lg` and
`shadow-md` do nothing. Group colours, gradients, durations, delays and easings have no utility: a component's `.css` reads the token.

## Scopes

Themes change values, never names, and set `color-scheme` for the native controls. Dark is `:root` and `[data-theme="dark"]`; light is `[data-theme="light"]`. The
attribute is set on `<html>`. There are no surface levels.

## Contrast below AA (owner's colours, pinned in `tokens.test.ts`)

On the accent fade, light `accent-strong` is 3.20–4.30:1 and `description` is 3.32:1 (dark) and 3.94:1 (light) at the
bright corner. Do not put `description` text on the fade.

## Adding a token

1. Look for a role with the same meaning; fix its value if it is wrong.
2. Register a new term in `vocabulary.md`.
3. Add the value to `source.ts`, for both themes if it is a colour; point a composite at a scale step.
4. Run `npm run tokens`.
5. Map it in `theme.css` if it needs a utility.
6. Cover it in `tokens.test.ts` (contrast for a new foreground or background).
