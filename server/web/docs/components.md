# Components

The layer of each is declared in its examples file and checked; a README in its folder says how to use it.

| Component | Layer | Owns | Barrel |
| --- | --- | --- | --- |
| `SbBox` | primitives | Layout: direction, gap, alignment, padding, margin, size; the element (`as`) | yes |
| `SbSurface` | primitives | The visual base: line, cut corner, fill | no (internal) |
| `SbScroll` | primitives | Scrolling and the scrollbar | yes |
| `SbText` | primitives | Type roles and tones | yes |
| `SbHeading` | primitives | Headings: rank and look (type classes shared with `SbText`) | yes |
| `SbIcon` | primitives | Icons: paths, sizes, accessible name | yes |
| `SbDivider` | primitives | The separating line | yes |
| `SbButton` | elements | A text button: emphasis, size, icon, loading | yes |
| `SbIconButton` | elements | A 44 px button with one icon | yes |
| `SbChip` | elements | The toggle (`aria-pressed`) | yes |
| `SbRadio` | elements | One native radio, ring and dot | yes |
| `SbCheckbox` | elements | One native checkbox, its box and check, and its text | yes |
| `SbBadge` | elements | The outlined tag | yes |
| `SbCard` | shells | The padded section: heading, line, action, content | yes |
| `SbListRow` | shells | A list row: its slots; static, button or link | yes |
| `SbField` | shells | Field chrome: label, input, text area, description, error | yes |
| `SbReadout` | shells | A label over a big number | yes |
| `SbActionGroup` | shells | A wrapping row of actions | yes |
| `SbStepper` | composites | A number with − and +: bounds, keys, `spinbutton` | yes |
| `SbSelect` | composites | One of a list in a field: a popover under it, a sheet on a phone; the list box keys; optional search field, segments and a notice in place of the rows | yes |
| `SbSegmented` | composites | One of a few, side by side: a native radio group | yes |
| `SbSplitButton` | composites | The main action and a chevron that opens a menu of the rarer ones above it | yes |
| `SbLayer` | composites | The layer: modal dialog, header with ×, scrolling body, footer | yes |
| `SbConfirm` | composites | The question before an action: CANCEL and the action | yes |
| `SbTable` | composites | A table; stacked rows on a phone | yes |
| `SbHeatMap` | composites | Training days as squares, the weeks that fit | yes |
| `SbPointChart` | composites | A line through values placed by date; point selection | yes |
| `SbBars` | composites | A row of small bars, one a week | yes |
| `SbMediaBar` | composites | The web media bar: transport and play ring, the song, trigger buttons and volume as far as they fit, More music controls | yes |
| `SbAppShell` | layouts | The app's frame: side menu or tab bar, the page's scroller, the media bar's place, the app's width | yes |
| `SbPage` | layouts | A page's heading, header row or top bar, and padding | yes |

The charts share `foundation/chart/`: the measured width, the one tab stop over the marks (`useChartCursor`), the
tooltip and the text alternative (`ChartTable`). Each draws SVG in real pixels.

Hover, pressed and focus of the controls come from one state layer, `src/ds/foundation/stateLayer.css` (class
`sb-state-layer`); no component draws its own.

`SbWidthProvider` and `useSbWidth` (`foundation/width.tsx`) name the measured width (`SbWidth`): phone under 600 px,
medium under 900, else wide; without a provider it follows the viewport. The modal behaviour of `SbLayer` and `SbConfirm` is
`foundation/useModalDialog.ts`.

`SbAppShell` is the app's one `SbWidthProvider` and `sb-shell` container. It hands `onNavigate` to the layouts inside
it through `foundation/navigation.ts`.
