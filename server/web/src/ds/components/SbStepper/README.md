# SbStepper

A number with − and +. Layer: composites.

```tsx
<SbStepper label={copy.weeklyTarget} value={target} min={1} max={7} onValueChange={setTarget}
  lessLabel={copy.targetLess} moreLabel={copy.targetMore} />
```

- Controlled: `value` with `onValueChange`, always within `min` and `max`, `step` (1) apart.
- `label`: the read-out name of the value; the visible label above it is the page's.
- `format` turns the number into its text (`90` → `1:30`); `unit` follows it, dim.
- Width: 44 | 64 | 44 px; in a stretching parent the middle takes the rest.
- Keyboard: the value is a `spinbutton` (↑ ↓, Home, End). At a bound a button is `aria-disabled` and keeps the focus.
- Types: `SbStepperProps` (`SbStepper.tsx`).
