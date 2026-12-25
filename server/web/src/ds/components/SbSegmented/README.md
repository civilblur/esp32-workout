# SbSegmented

A few choices side by side, one chosen. Layer: composites.

```tsx
<SbSegmented label={copy.range} options={ranges} value={range} onValueChange={setRange} width={phone ? 'full' : 'auto'} />
```

- Controlled: `value` with `onValueChange`; `T` is the values' union. `options`: `SbOptionItem`.
- `label`: the group's read-out name. `width`: `auto`, or `full` with equal segments.
- Native radios in a `radiogroup`: one tab stop, arrow keys choose.
- Types: `SbSegmentedProps` (`SbSegmented.tsx`).
