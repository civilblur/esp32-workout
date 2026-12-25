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
- `status` is a live region. Sections sit 32 px apart when wide, else 24.
- Types: `SbPageProps`, `SbPageLink`, `SbPageTitlePlacement` (`SbPage.tsx`).
