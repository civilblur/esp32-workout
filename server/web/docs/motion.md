# Motion

The rules are DESIGN-LANGUAGE "Motion (web app)": fades and line draws of 150–300 ms, played once when a part
appears, nothing looping, nothing with reduced motion. This is how the design system does it.

## Where it lives

| Piece | Holds |
| --- | --- |
| `src/ds/tokens/source.ts` | Durations, delays and easings, for CSS (`--sb-duration-*`, `--sb-delay-*`, `--sb-easing-*`) and TypeScript (`durationValues`, `delayValues`, `easingValues`) |
| `src/ds/foundation/motion.css` | The shared keyframes (`sb-enter`, `sb-fade-in`, `sb-draw-x`, `sb-draw-frame`, `sb-count`, …) and `@property --sb-readout-count` |
| `src/ds/foundation/motion.ts` | `prefersMotion`, `useSbEntering` (a part's entrance window), `leaveGhost` (a closed layer's fading copy), `CHART_ENTER_MS` |
| The component's `.css` | Its motion rules, in one block at the end |

## Rules

- Every rule that moves something (an `animation`, a `transition` of a transform) is inside
  `@media (prefers-reduced-motion: no-preference)`. `scripts/check-styles.ts` fails one that is not. With reduced
  motion, or no answer (jsdom), nothing moves and every part is where it ends.
- A motion plays once, when its part appears: a CSS animation on mount, with `animation-fill-mode: backwards`, so the
  end state is the part's own style and nothing is left behind. A part that can appear again by itself (the page's
  sections, a chart's columns after a resize) moves only while its root has `data-entering` (`useSbEntering`), which
  ends after the entrance's window.
- Only opacity, transforms and paint (a line's dash, a clip, a background's size, colour) move: never a box's size or
  place, so no motion shifts the layout. A part that would change width (a counting figure) keeps its final width.
- No motion blocks input: nothing takes `pointer-events` away from the page, and a closing layer is closed at once;
  what fades out is a closed copy (`leaveGhost`).
- Delays come from the page's stagger: a section sets `--sb-page-section-delay`, and the parts inside (a divider, a
  card's line, a counting figure) start with it. A chart starts a short step later (`--sb-chart-delay`), when its
  section is mostly in, so its draw is seen.

## What moves

| Part | Motion |
| --- | --- |
| `SbPage` | While entering: its sections fade and rise in, 40 ms apart (8 steps at most); the header's or top bar's line draws in |
| `SbDivider` | Draws in from its start |
| `SbSurface` (cut, outlined) | Its line draws in from the left (the frame's paint grows; the face hides all but the edge) |
| `SbReadout` with `countUp` | A whole number counts up from 0; the counter is drawn over the clear figure (the stats' consistency figures; not THIS WEEK) |
| `SbPointChart` | The line and the area under it are uncovered together across the plot, each point and value shows as it is reached |
| `SbBars` | Each bar grows from the baseline in a wave |
| `SbHeatMap` | The squares fill in a wave, oldest first, top to bottom |
| `SbLayer`, `SbConfirm` | The scrim fades in, the opaque box grows from 97 % (full screen: there at once, its body enters, and gone at once on close); closing, the box is gone at once and a closed copy's scrim fades out over the page |
| `SbAppShell` | The current item's marker (side menu: its fill and line) slides to the item opened, whose text turns accent as it arrives; the one-shot scan line on the first load |
| `sb-state-line` | The hover line sweeps in from the start; not on the current page's item |
| `sb-state-layer` | The focus ring settles onto its control |
| `SbButton`, `SbIconButton` | A press gives a little (97 %) |

## Testing

- Unit tests: motion is off; `setPrefersMotion(true)` (`test/setup.ts`) turns it on for a test, with fake timers for
  the entrance windows.
- `npm run e2e`: the walk runs with reduced motion; `e2e/motion.spec.ts` runs after it with motion on and checks that
  the motion runs, changes only paint, ends where the walk is, does not loop or play again, and that a closing layer
  gives input back at once.
