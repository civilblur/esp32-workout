# SbCheckbox

One on/off choice with its text beside it (Settings → HOME ASSISTANT's "Play workout music when a session starts").
Layer: elements.

```tsx
<SbCheckbox label={copy.autoWorkoutMusic} checked={auto} onCheckedChange={setAuto} />
```

- A native checkbox under the mockups' 18 px box and its check, in a 44 px target; the text is its label, so a press on
  it ticks the box too.
- `checked`, `onCheckedChange`: controlled only. `disabled`: it does nothing.
- `className` goes to the root (`label`); `ref` and other attributes to the `input`.
- Hover, pressed and focus: `foundation/stateLayer.css`.
- Types: `SbCheckboxProps` (`SbCheckbox.tsx`).
