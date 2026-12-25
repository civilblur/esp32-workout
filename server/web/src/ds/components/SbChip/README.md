# SbChip

The GLOSSARY "Toggle": a button that is on or off (`aria-pressed`). Layer: elements.

```tsx
<SbChip label={copy.back} pressed={groups.has('back')} onPressedChange={(on) => setGroup('back', on)} />
```

- `label`, `pressed`, `onPressedChange`: controlled only. `disabled`: unavailable.
- Hover, pressed-down and focus: `foundation/stateLayer.css`.
- Types: `SbChipProps` (`SbChip.tsx`).
