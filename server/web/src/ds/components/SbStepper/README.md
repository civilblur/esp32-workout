# SbStepper

A number with − and +. Layer: composites.

```tsx
<SbStepper label={copy.weeklyTarget} value={target} min={1} max={7} onValueChange={setTarget}
  lessLabel={copy.targetLess} moreLabel={copy.targetMore} />
```

- Controlled: `value` with `onValueChange`, always within `min` and `max`, `step` (1) apart.
- `stepTo`: where a press goes when the numbers are not evenly apart (the dumbbell load's ENTERED: the next load the
  plates make). It gives the number lower or higher than `value`, or `null` where there is none, and that button is
  grey. The arrow keys follow it; PageUp, PageDown, Home and End do nothing then.
- `label`: the read-out name of the value; the visible label above it is the page's. `aria-labelledby` points the
  value at that label and wins over `label`.
- `format` turns the number into its text (`90` → `1:30`). `unit` is read out after it (`8.25 kg`) but not shown: the
  visible label carries the unit, `WEIGHT (KG)`, so the number has its room and keeps one size (owner 2026-12-27).
- Width: 136 px at its narrowest (44 | 46 | 44 and the outline); in a stretching parent the middle takes the rest.
- `size`: `md` (44 px buttons), `lg` (56 × 48 px, the phone's exercise editor), or `xl` (56 × 56 px and a 40 px value,
  the dumbbell calculator).
- Keyboard: the value is a `spinbutton` (↑ ↓, PageUp and PageDown for ten steps, Home, End). At a bound a button is `aria-disabled` and keeps the focus.
- Types: `SbStepperProps` (`SbStepper.tsx`).
