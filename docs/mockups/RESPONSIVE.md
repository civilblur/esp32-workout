# Web app: width rules (owner, 2026-12-24)

Owner: "All the webapp pages need consider smaller viewport and what it should do to respond to its width change."
Every web page follows these rules. The mockups show two widths: **wide** (1280) and **phone** (390).

## Widths

| Page width | Name | Navigation | Content |
| --- | --- | --- | --- |
| ≥ 900 px | wide | side menu, 220 px, as now | max 1200 px wide, 32 px padding, grids in columns |
| 600–899 px | medium | phone navigation | 24 px padding, grids drop to 2 columns |
| < 600 px | phone | phone navigation | 16 px padding, one column |

The real app decides by the page's width (CSS container or media queries). The mockups pick a layout with a
`viewport` tweak (`wide` | `phone`), so both can be checked on the canvas.

**No switching back and forth** (owner, 2026-12-25: at 908 px "it switches back and forth between desktop and mobile
size and constantly flickers"). The app's width (`SbWidthProvider`) goes down a size as soon as the page is under the
threshold, and up only 16 px past it (from medium, wide from 916 px; from phone, medium from 616 px). Anything that
narrows the page only in the wider layout, such as a 15 px scrollbar, then cannot flip it for good. The page itself
never scrolls (one scroll per page, below), so no scrollbar narrows it in the first place.

**One scroll per page** (owner, 2026-12-25: "there is double scroll now ... I see a scroll inside, then an outer
one"). The shell's content area scrolls; the document never does, and a panel inside the page gets no scrollbar of
its own. The one exception is a deliberate split: a list and its editor side by side, each scrolling on its own at the
full height, with no outer scroll. How: the shell clips anything past the window, and a scroller (`SbScroll`) is the
containing block of what it scrolls, so a part placed absolutely inside it (a visually hidden label) stays in it.
`e2e/layout.spec.ts` checks every page at 1280 × 800, 1440 × 900, 1024 × 1366, 908 × 1000 and 390 × 844 with real
scrollbars.

**The page's actions stay in reach** (owner, 2026-12-25: "save button should be sticky too when editing routines ...
and exercises, and other part that might be similar pattern"). A page's actions (SAVE, NEW ROUTINE, the range switch)
are in its header. Wide, the header (breadcrumb, title, status, actions) stays at the top of the content as it
scrolls, with its line under it, as the phone's 56 px top bar always has; on a phone the bar is at the top, clear of
the tab bar. So an editor's SAVE and its unsaved-changes status are always in view and take a click, however long the
editor. An action that belongs to one section (PAIR A DEVICE, ADD USER, + ADD EXERCISE) stays with its section. A
layer's own actions are in its footer, outside its scroller. `e2e/layout.spec.ts` scrolls each editor to its end at
1280 × 800, 1024 × 1366 and 390 × 844 and checks SAVE.

## Phone navigation

- **Top bar, 56 px:** the page title on the left (item size, 20 px), at most one page action on the right (e.g.
  `SAVE`, `+ ADD`). Sub-pages show `‹` + the parent's name instead of the title on the left.
- **Bottom tab bar, 64 px, fixed:** five tabs, icon above a 12 px label, same icons as the side menu:
  `HOME` (the dashboard; "DASHBOARD" does not fit a 78 px tab, and the device says HOME), `STATS`, `ROUTINES`, `EXERCISES`, `MORE`. The current tab is in the accent with a 2 px accent line on
  top (as the device's nav). `MORE` lists `EQUIPMENT`, `SETTINGS` and `LOG OUT` as rows.
- Device sync status ("Workout display, synced 07:30") moves from the side menu's foot to the top of `MORE`.

## Content

- One column; sections keep their order from the wide page, most-used first.
- Rows of readouts wrap: at most 2 readouts per line.
- Tables become stacked rows: the row's main value as the first line, the rest as label/value pairs, the row's
  action as a 44 px button on the right.
- Charts take the full width; keep their height; show fewer axis labels; hover details become tap details.
- Segmented switches (ranges, metrics) take the full width when they don't fit.
- Every control is at least 44 px tall. No horizontal scrolling of the page.
- Long pages scroll under the fixed top and bottom bars.

## Mockup files

- Each web page gets a `viewport` tweak (`wide` default, `phone`).
- Each page gets a phone board: `Web<Page>Phone.dc.html`, a wrapper like `LightHome.dc.html`:
  `<dc-import name="Web<Page>" viewport="phone" theme="{{theme}}" hint-size="390px,<height>px">`, 390 wide; height =
  the full phone page height (the board shows the whole scroll length).
