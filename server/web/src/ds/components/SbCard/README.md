# SbCard

The padded section: a heading, a line, an action and content, outlined with the cut corner. Layer: shells.

```tsx
<SbCard title={copy.devices} action={<SbButton label={copy.pair} />}>…</SbCard>
```

- `title` (level 2, names the section), `description`, `action` (free slot), `cut` (on), `as` (`section` or `div`).
- Padding is the card's: 16 px; 16 / 24 / 24 px from 600 px of the `sb-shell` container (the app's shell declares it).
- `bodyPy="none"`: a card of nothing but rows runs them to its own lines (the Routines list).
- Content sits 16 px apart: wrap rows that touch in one `SbBox`.
- A `SbListRow` inside: a button, link or selected row runs edge to edge; a plain row sits inside the padding, without the mark's space.
- Types: `SbCardProps` (`SbCard.tsx`).
- `sticky`: the header stays at the top of the scroller the card is in, opaque, while the body scrolls under it (the
  exercise list in its pane).
