# SbListRow

A row of a list, at least 56 px: start, label and description, value, end, `›`. Layer: shells.

```tsx
<SbListRow label={routine.name} description={summary} badgeLabel={copy.next} chevron href={path} />
```

- `label` carries the message; `description` is the second line. `value` with `valueTone` (`SbTone`).
- `onClick` makes it a button, `href` a link (which also takes `onClick`); with neither it is static. Put controls in
  `end` only on a static row.
- `selected`: 2 px accent mark and accent fade, told by the list (the row keeps no state).
- `ariaLabel`: a button's or link's name. `badgeLabel`: a plain accent tag beside the label (`NEXT`). `chevron`, `start`, `end`.
- `truncate`: label, description and value each on one line with an ellipsis. `size`: `lg` (18 px) or `md`, the
  exercise list's 16 px.
- A line under every row and one above the first: rows of one list are siblings, or one per `li`.
- Pads itself (16 px, 24 px from 600 px of `sb-shell`); in a `SbCard` see its README.
- Types: `SbListRowProps` (`SbListRow.tsx`).
