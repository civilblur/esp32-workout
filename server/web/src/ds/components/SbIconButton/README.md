# SbIconButton

A 44 × 44 px button with one icon. Layer: elements.

```tsx
<SbIconButton icon="close" label={copy.removeHandle} onClick={remove} />
```

- `icon`: `SbIconName`. `label`: the button's accessible name, required.
- `variant`: `SbIconButtonVariant`, `ghost` (default, bare) or `secondary` (outlined).
- `tone`: `default` (on-surface: − / +, close) or `description` (dim: remove, drag).
- `iconSize`: `SbIconSize`, 16 px (default), 20 or 24; the button stays 44.
- `disabled`: unavailable. `aria-disabled` looks and acts the same but keeps the focus (a reorder arrow at the end).
- Hover, pressed and focus: `foundation/stateLayer.css`.
- Types: `SbIconButtonProps` (`SbIconButton.tsx`).
