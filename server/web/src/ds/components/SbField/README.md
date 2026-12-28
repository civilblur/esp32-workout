# SbField

A label above one control, with its description and error. Layer: shells.

```tsx
<SbField label={copy.name} error={nameError}>
  <SbField.Input value={name} onValueChange={setName} maxLength={40} />
</SbField>
```

- `label` names the control; `labelHidden` hides it from the eye only (table cells).
- `error` marks the control invalid and describes it, in the warning colour; `description` describes it too.
- Controls: `SbField.Input` (`text`, `password`, `number`) and `SbField.TextArea` (3 rows; `grows`: its height follows
  its text, from `rows` lines up). Each is controlled (`value`, `onValueChange`), takes its element's attributes,
  `className` and `ref`, and works only inside `SbField`. A choice from a list is `SbSelect` (composites), which takes
  the field's label and description the same way (`fieldContext.ts`: `useSbField`).
- `SbOptionItem` (`value`, `label`, `disabled`, `start`) is the option of `SbSelect` and `SbSegmented`.
- Types: `SbField.tsx`.
