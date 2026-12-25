# SbPointChart

A line through values placed by date. Layer: composites.

```tsx
<SbPointChart label={summary} points={points} first={from} last={to} unit="KG" size="lg"
  selectedKey={key} onPointSelect={setKey} />
```

- `size="sm"`: the line in a card. `lg`: unit, y ticks, value labels (those that would touch are left out), area.
- `marked` (new best) is filled, `current` (this week) is in the accent; both are also said in words.
- Hover picks the nearest point by date; one tab stop, arrows, Home, End; with `onPointSelect` points are buttons
  (click, Enter, Space; again or Escape clears).
- A focusable chart must not sit inside a button or link.
- The points are also a table read out only.
- `layout.ts`: the pure date axis (`dayNumber`, `scaleX`, `niceTicks`, `monthTicks`, `thinTicks`, `groupWeeksByMonth`,
  `formatDay`).
- Types: `SbPointChartProps`, `SbChartPoint` (`SbPointChart.tsx`).
