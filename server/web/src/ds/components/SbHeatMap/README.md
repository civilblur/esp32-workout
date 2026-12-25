# SbHeatMap

Training days as squares: a column a week, Monday first, grouped by month. Layer: composites.

```tsx
<SbHeatMap label={copy.trainingDaysAlt} weeks={weeks} />
```

- `weeks`: `SbHeatWeek`, oldest first; `current` draws its days in the accent, `futureFrom` leaves the rest blank.
- Squares are 12 px and never scale: it shows the newest weeks that fit its width, and tells their number through
  `onShownWeeksChange`. `heatMapWidth(weeks)` is the width that shows them all.
- Hover or focus a week for its days; one tab stop, arrows, Home, End; Escape puts the tooltip away.
- Every week, shown or not, is in a table read out only.
- Types: `SbHeatMapProps`, `SbHeatWeek` (`SbHeatMap.tsx`).
