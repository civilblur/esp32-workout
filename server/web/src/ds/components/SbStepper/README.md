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
- Held: a − or + held 400 ms steps once, then once every 150 ms until released, at the end of its way, or the finger
  slides off (the board's stepper: LVGL's long press, `kRepeatMs`; no speed-up). The release steps no more.
- Typed: a tap on the value (or Enter on it) opens a text field over it with the phone's number keyboard
  (`inputMode`: `numeric` for whole steps, else `decimal`). Enter or leaving it takes the number, Escape leaves it.
  `parse` reads the text in the shown unit (`parseKg`: `"80"` → `80000` g); without it a plain number, point or comma.
  The number is kept within `min` and `max` and put on the steps' grid (from `min`); with `stepTo` only bounded. Enter
  on text that is no number keeps the field open, marked `aria-invalid`, its text selected; leaving it changes nothing.
  While typed, a line under the field (over what lies below, so nothing moves) says what the number will be stored as
  where that differs from the text ("130 → 2:15", "9 → 7"); before the text is a number it shows `entryHint` (the rest:
  "Plain digits are seconds"). A key's click on a button always steps; a stepper made `disabled` mid-hold stops.
- `xl` steps a long figure down so it stays between the buttons, as the board's stepper does: 40 px up to 4 characters,
  32 px for 5, then the plain title; a typed text by its own length.
- Keyboard: the value is a `spinbutton` (↑ ↓, PageUp and PageDown for ten steps, Home, End). At a bound a button is `aria-disabled` and keeps the focus.
- Types: `SbStepperProps` (`SbStepper.tsx`).
