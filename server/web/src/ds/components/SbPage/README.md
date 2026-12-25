# SbPage

A page: its level 1 heading, header and padding. Layer: layouts. Put it in `SbAppShell`.

```tsx
<SbPage title={name} back={list} breadcrumb={list} status={dirty ? copy.unsaved : undefined} actions={save}>…</SbPage>
```

- Wide: a header row (breadcrumb, headline, then status and actions), padding 24 / 32 / 32, at most 1200 px.
- Medium and phone: a 56 px top bar that stays at the top, with the title, or `back` in its place, then status and
  **one** action. Padding 24 (medium), 16 (phone).
- `titlePlacement` (with `back`, below 900 px): `hidden` (read out only), `bar` (centred; the status moves under the
  bar), `body` (a headline over the content).
- `status` is a live region. Sections sit 32 px apart when wide, else 24.
- Types: `SbPageProps`, `SbPageLink`, `SbPageTitlePlacement` (`SbPage.tsx`).
