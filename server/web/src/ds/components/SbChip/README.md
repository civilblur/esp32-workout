# SbChip

The GLOSSARY "Toggle": a button that is on or off (`aria-pressed`). Layer: elements.

```tsx
<SbChip label={copy.back} pressed={groups.has('back')} onPressedChange={(on) => setGroup('back', on)} />
```

- `label`, `pressed`, `onPressedChange`: controlled only. `disabled`: unavailable. `start`: a free slot before the
  label (a muscle group's figure), hidden from screen readers: the label names the chip.
- Hover, pressed-down and focus: `foundation/stateLayer.css`.
- Types: `SbChipProps` (`SbChip.tsx`).
