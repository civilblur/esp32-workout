# SbRadio

One radio without a visible text, 44 × 44 px (a table's "default" column). Layer: elements.

```tsx
<SbRadio name="default-handle" value={id} label={copy.makeDefault(name)} checked={isDefault} onCheckedChange={pick} />
```

- A native radio: radios with one `name` are one choice, and the arrow keys move and check.
- `label`: its accessible name. `checked`, `onCheckedChange`: controlled only.
- `className` goes to the root; `ref` and other attributes to the `input`.
- Hover, pressed and focus: `foundation/stateLayer.css`.
- Types: `SbRadioProps` (`SbRadio.tsx`).
