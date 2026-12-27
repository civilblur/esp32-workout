# Motion

The rules are DESIGN-LANGUAGE "Motion (web app)": fades and line draws of 150–300 ms, played once when a part
appears, nothing looping, nothing with reduced motion. This is how the design system does it.

## Where it lives

| Piece | Holds |
| --- | --- |
| `src/ds/tokens/source.ts` | Durations, delays and easings, for CSS (`--sb-duration-*`, `--sb-delay-*`, `--sb-easing-*`) and TypeScript (`durationValues`, `delayValues`, `easingValues`) |
| `src/ds/foundation/motion.css` | The shared keyframes (`sb-enter`, `sb-fade-in`, `sb-draw-x`, `sb-draw-frame`, `sb-count`, …) and `@property --sb-readout-count` |
| `src/ds/foundation/motion.ts` | `prefersMotion` (also in the barrel, for an app part that plays its own motion), `useSbEntering` (a part's entrance window), `leaveGhost` (a closed layer's fading copy), `CHART_ENTER_MS` |
| The component's `.css` | Its motion rules, in one block at the end |

## Rules

The one part that moves on a change, not when it appears, is the dumbbell drawing's plates (DESIGN-LANGUAGE "Motion
(web app)", "Dumbbell plates"). It plays its runs itself with the Web Animations API, only while `prefersMotion()`, each
animation filling backwards only and timed from the run's start, so what is left after it is the drawing's own end state.

- Every rule that moves something (an `animation`, a `transition` of a transform) is inside
  `@media (prefers-reduced-motion: no-preference)`. `scripts/check-styles.ts` fails one that is not. With reduced
  motion, or no answer (jsdom), nothing moves and every part is where it ends.
- A motion plays once, when its part appears: a CSS animation on mount, with `animation-fill-mode: backwards`, so the
  end state is the part's own style and nothing is left behind. A part that can appear again by itself (the page's
  sections, a chart's columns after a resize) moves only while its root has `data-entering` (`useSbEntering`), which
  ends after the entrance's window. Given its root (SbPage does), the window also lasts until no entrance inside is
  still to play, so a section that appears near its end plays all of its entrance; one that appears after it comes at
  once (its own lines, figures and charts still draw in). Nothing is cut off halfway.
- Only opacity, transforms and paint (a clip, a background's size, colour) move: never a box's size or
  place, so no motion shifts the layout. A part that would change width (a counting figure) keeps its final width.
- No motion blocks input: nothing takes `pointer-events` away from the page, and a closing layer is closed at once; what
  fades out is a closed copy of the dialog alone, its scrim (`leaveGhost`), in `body` or in the open dialog it was
  opened from. A full-screen layer leaves none.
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
| `SbSelect` | The popover fades in as it opens (`short`); the phone's sheet moves as a layer does |
| `SbLayer`, `SbConfirm` | The scrim fades in, the opaque box grows from 97 % (full screen: there at once, its body enters, and gone at once on close); closing, the box is gone at once and a closed copy's scrim fades out over the page (or over the dialog it was opened from) |
| `SbAppShell` | The current item's marker (side menu: its fill and line) slides to the item opened, whose text turns accent as it arrives; on a resize it moves with the items at once (`data-instant`); the one-shot scan line on the first load |
| `sb-state-line` | The hover line sweeps in from the start; not on the current page's item |
| `sb-state-layer` | The focus ring settles onto its control |
| `SbButton`, `SbIconButton` | A press gives a little (97 %) |
| `DumbbellDrawing` (app) | Each load change: plates slide off then on, the shaft's end steps out and back in (`model/dumbbellMotion.ts`, played by `app/graphics/dumbbellPlates.ts` with `Element.animate`, `settle` easing) |

## Testing

- Unit tests: motion is off; `setPrefersMotion(true)` (`test/setup.ts`) turns it on for a test, with fake timers for
  the entrance windows.
- `npm run e2e`: the walk runs with reduced motion; `e2e/motion.spec.ts` runs after it with motion on and checks that
  the motion runs, changes only paint, ends where the walk is, cuts nothing off (also with stats answers that come
  late), does not loop or play again, and that a closing layer gives input back at once. It records what moved from the
  browser's own animation and transition events and the `data-entering` mutations (an init script), not by sampling, so
  a slow machine cannot hide a motion; the properties come from the recorded animations' keyframes in the page's style
  sheets. Web Animations (`Element.animate`) are recorded by wrapping it, with the properties of their keyframes; the
  dumbbell check holds a run part way in to look at it (`window.__motionHold`), and checks that a tap mid-run cuts the
  old run off and the end equals a still drawing. With reduced motion it walks the dashboard, Stats and a layer and records nothing moving.
