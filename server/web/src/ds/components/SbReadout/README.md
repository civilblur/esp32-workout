# SbReadout

A label over a big number: `THIS WEEK`, `1 / 2`. Layer: shells.

```tsx
<SbReadout label={copy.thisWeek} value="1" unit="/ 2" tone="accent" description={copy.more(1)} />
```

- `value` with `unit` after it; `size` `2xl` (40 px) or `3xl` (72 px); `tone` `default` or `accent`; `descriptionTone`
  `description` (dim) or `default`.
- `countUp`: a whole-number value counts up from 0 once, when it first shows (300 ms, with motion on). A later value
  shows as it is. The figure stays in the text for reading and holds its width, so nothing moves; leave it off for a
  value that is not a count (a pairing code, days ago).
- No line beside it and no padding: the page places it.
- Types: `SbReadoutProps` (`SbReadout.tsx`).
