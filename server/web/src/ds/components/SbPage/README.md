# SbPage

A page: its level 1 heading, header and padding. Layer: layouts. Put it in `SbAppShell`.

```tsx
<SbPage title={name} back={list} breadcrumb={list} status={dirty ? copy.unsaved : undefined} actions={save}>…</SbPage>
```

- Wide: a header row (breadcrumb, headline, then status and actions), padding 24 / 32 / 32, at most 1200 px.
- Medium and phone: a 56 px top bar that stays at the top, with the title, or `back` in its place, then status and
  **one** action. Padding 24 (medium), 16 (phone). A status too long for its room takes two lines: it is never cut,
  and nothing under the bar moves when it appears. A long `back.label` gives way to both: two lines, then an ellipsis.
- `titlePlacement` (with `back`, below 900 px): `hidden` (read out only), `bar` (centred; the status moves under the
  bar), `body` (a headline over the content, which wraps rather than cuts).
- `media` (free slot) and `description` (text) go with the large title: in the wide header `media` stands before the
  title block and `description` under the title; with `titlePlacement="body"` `media` ends the headline's row. The
  top bar shows neither: a page that needs the line elsewhere below 900 px draws it in its content.
- `bodyPx="none"` (medium and phone only): rows such as `SbListRow` reach the screen's edges, on their own padding.
  Give anything else in that page its inset with `SbBox px="md"`.
- `titleLabel` (with `titleLabelTone`, `description` by default): a label over the title, saying what is so about
  what the page shows (the session page's IN PROGRESS). The title then takes a list row's size, wide and in the top
  bar, where both stand after `back` on one line each and `titlePlacement` has no say. `back.ariaLabel`: the link's
  read-out name where its label is not enough. `back.labelHidden`: the chevron alone in a 44 px square (the session
  page's way to HOME, owner 2026-12-27), read out by `ariaLabel`.
- `height="full"`: the page takes the room its parent flex column leaves (the app's frame is one as high as the shell's
  scroller, with the server banner under the page) and its column is a flex column, so a section with `grow` takes the
  room left (the session page's list over its form on a phone). Wide, its body has no bottom padding: the content is
  panes that each scroll to the window's bottom edge (a list beside its editor, RESPONSIVE.md "One scroll per page"). `bodyPy` (medium and phone): the body's
  padding above and below; `none` puts the content against the top bar.
- The shell's `pill` ends the top bar (at most 12rem, a long `label` cut before its last `·`; under 600 px its `shortLabel` where the bar has `back` or
  `actions`, and a `titlePlacement="bar"` title is centred in the room left). `hidePill` leaves it out.
- `status` is a live region. Sections sit 32 px apart when wide, else 24.
- Types: `SbPageProps`, `SbPageLink`, `SbPageTitlePlacement` (`SbPage.tsx`).
