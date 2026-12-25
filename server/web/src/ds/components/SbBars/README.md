# SbBars

A row of small bars, one a week. Layer: composites.

```tsx
<SbBars label={summary} bars={weeks} average={6.5} max={largest} colorGroup="chest" />
```

- `bars`: `SbBarItem`; `label` names the bar in the tooltip and table; without it the `key` does
  (a `YYYY-MM-DD` key reads as a date).
- `helping` is stacked at half strength; `current` gets a band; `average` is a dashed line, also said in words.
- `colorGroup` takes that group's colour (6 px bars); without it neutral, 12 px. The group's name stands beside it.
- Give rows that are compared the same `max`.
- Hover or focus a bar; one tab stop, arrows, Home, End; Escape puts the tooltip away.
- Types: `SbBarsProps`, `SbBarItem` (`SbBars.tsx`).
