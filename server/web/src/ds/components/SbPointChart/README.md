# SbPointChart

A line through values placed by date. Layer: composites.

```tsx
<SbPointChart label={summary} points={points} first={from} last={to} unit="KG" size="lg"
  selectedKey={key} onPointSelect={setKey} />
```

- Both sizes draw the line and its area. `lg` adds the unit, y ticks and value labels (those that would touch are
  left out).
- `detail`: the page's line about a point (routine and variant); the tooltip's title already has the weekday date.
- `valueText`: the page's own reading of a point (`57.5 KG × 7`), in place of value, unit and `valueLabel` in the
  tooltip, name and table; `dayText` does the same for the date.
- `interactive={false}`: only a picture named by `label`, in `span`s, for a card that is one button.
- `tooltipHidden`: no tooltip, where the page has its own detail box (phone).
- `marked` (new best) is filled, `current` (this week) is in the accent; both are also said in words.
- Hover picks the nearest point by date; one tab stop, arrows, Home, End; with `onPointSelect` points are buttons
  (click, Enter, Space; again or Escape clears).
- An interactive chart must not sit inside a button or link.
- The points of an interactive chart are also a table read out only.
- `layout.ts`: the pure date axis (`dayNumber`, `scaleX`, `niceTicks`, `monthTicks`, `thinTicks`, `groupWeeksByMonth`,
  `formatDay`, `formatWeekday`).
- Types: `SbPointChartProps`, `SbChartPoint` (`SbPointChart.tsx`).
