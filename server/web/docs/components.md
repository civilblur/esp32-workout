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
