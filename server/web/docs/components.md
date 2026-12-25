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
| `SbBadge` | elements | The outlined tag | yes |
| `SbCard` | shells | The padded section: heading, line, action, content | yes |
| `SbListRow` | shells | A list row: its slots; static, button or link | yes |
| `SbField` | shells | Field chrome: label, input, select, text area, description, error | yes |
| `SbReadout` | shells | A label over a big number | yes |
| `SbActionGroup` | shells | A wrapping row of actions | yes |

Hover, pressed and focus of the controls come from one state layer, `src/ds/foundation/stateLayer.css` (class
`sb-state-layer`); no component draws its own.
