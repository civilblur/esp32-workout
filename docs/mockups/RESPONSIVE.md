# Web app: width rules (owner, 2026-12-24)

Owner: "All the webapp pages need consider smaller viewport and what it should do to respond to its width change."
Every web page follows these rules. The mockups show two widths: **wide** (1280) and **phone** (390).

## Widths

| Page width | Name | Navigation | Content |
| --- | --- | --- | --- |
| ≥ 1280 px | wide | side menu, 220 px, as now | max 1200 px wide, 32 px padding, grids in columns |
| 900–1279 px | wide (tablet) | menu rail, 96 px; MENU opens the side menu as a layer | 24 px padding; a list's editor beside it where both fit, else a panel over it |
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
full height, with no outer scroll (owner 2026-12-27: "make the exercise list and the editor on the right
independently scrolled …", mockup `web-followups-2.html`): the exercises and a routine's rows with its selected
exercise, wherever they stand side by side. The page then holds still under its header (SAVE in it), the panes reach
the window's bottom edge, a picked row's editor starts at its top and the list stays where it was. Equipment has no
list with an editor beside it and keeps one scroll; the tablet's editor panel and the phone's pages are unchanged.
How: the shell clips anything past the window, and a scroller (`SbScroll`) is the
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

## Tablet (owner, 2026-12-26: "you cannot have that you mark to switch view of the editor when the editor has collapsed to way far down")

Mockup `WebTablet.dc.html` (1024 × 1366, 1366 × 1024, 908 × 1000).

- **Menu rail** (900–1279 px, the shell's own width): the side menu folds to 96 px, each item its icon over the tab
  bar's 12 px label (the side menu's own words, so the word seen is the link's name), the current one marked as in the
  side menu. `MENU` (Open menu) at its top opens the side menu itself (items, device status, account, version, under
  the title MENU) as a layer from the left: ×, Escape or a press beside it closes it; picking an item goes there and
  closes it. Folding the menu does not change the shell's width, so it cannot switch back and forth.
- **An editor never stacks under its list.** Where a list and its editor fit side by side (in the page's column: the
  exercises need 976 px, with each name and muscles line whole; a routine's rows and its selected exercise 928 px),
  they sit side by side, never wrapping. Under that the editor is a **panel** from the right over the list (28rem, at
  most the window less the rail): scrim, × (through the unsaved-changes guard), Escape, a press on the scrim; the
  focus is held in it and goes back to the row it was opened from. Its SAVE and the unsaved-changes status are in its
  foot (in a routine's panel it says SAVE ROUTINE: it saves the routine). Exercises: the address names the exercise,
  so back and forward open and close it; nothing opens by itself, and a page narrowed from side by side closes the
  panel unless it holds unsaved changes. A routine: a row's exercise (its name, with a chevron, and its icon) opens it
  as an entry of the page's history, as the phone's sub-view is; the rotation and DELETE ROUTINE come under the rows.
  The fit is measured on the column (`useSbFits`), with the 16 px margin going up, and the content keeps its
  scrollbar's room, so it cannot switch back and forth either.
- The rail reaches 1279 px so the fit only grows with the window (review T6, coordinator's ruling 2026-12-26,
  reversible): with the side menu from 1200 px the exercises' column was narrower than beside the rail, and from 1200
  to about 1275 px the editor went back to a panel. At 1280 px with the side menu the exercises' column is 981 px.
- Audit: Exercises and Routines have the pattern; Equipment edits its rows in place and Settings is sections (no
  separate editor); Stats and the dashboard have no editor. The phone (< 900 px) already gives an editor a page of its
  own.

## Media bar (owner, 2026-12-27; plan 6e)

GLOSSARY "Web media bar"; mockups `WebSession.dc.html` (its `media` tweak: every state, wide and phone),
`WebDashboard.dc.html` (wide), `WebTablet.dc.html` (states `session`, `session medium`). The bar lives in the shell.

| Page width | When | Where | Beside the song (the rest in More music controls, ⋯) |
| --- | --- | --- | --- |
| ≥ 1280 px (side menu) | always | the window's foot, the page's column wide (the side menu keeps its height) | volume, and every trigger button that fits; as many keep their labels as leave each its room, the bolts first and WORKOUT MUSIC (its own glyph) last, the others as glyphs alone (owner 2026-12-29; the sample: both labelled, no ⋯) |
| 900–1279 px (menu rail) | while a session runs, on every page; on the session page | the window's foot, beside the rail | as ≥ 1280 px (1024: SHUFFLE PLAYLIST labelled, the WORKOUT MUSIC glyph, volume) |
| 600–899 px (phone navigation) | while a session runs, on every page; on the session page | above the tab bar, both shown | every trigger button as its glyph alone, named by its label, as many as leave the song its room (owner 2026-12-29); volume in ⋯ (768: both sample buttons) |
| < 600 px | on the session page | in the tab bar's place (the session's back is the chevron alone, 44 × 44, to HOME); no media player chosen: the tab bar stays | the trigger buttons as glyphs, as many as leave the song 6rem (390 px: WORKOUT MUSIC's alone; 430 px: two); the others and volume in ⋯ |

"On the session page" is as soon as a routine is open, before its first set too, as the device's session screen
(owner 2026-12-29). What fits beside the song (8rem at least) goes in this order: WORKOUT MUSIC, volume, the other trigger buttons; shown
ones keep their order. The phone keeps the bar to the session page because elsewhere the tab bar is the only way
between pages. Tablet and desktop show no bar while neither a media player nor a trigger button is stored (R19).
Home Assistant unreachable, logged out or the env login refused: every control off and why in the song's place; no
media player chosen (wider than a phone): "Choose a media player in Settings", the trigger buttons still work. All
four notices are links to Settings → HOME ASSISTANT (`/settings#home-assistant`, scrolled into view).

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
