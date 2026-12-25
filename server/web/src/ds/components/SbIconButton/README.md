# SbIconButton

A 44 × 44 px button with one icon. Layer: elements.

```tsx
<SbIconButton icon="close" label={copy.removeHandle} onClick={remove} />
```

- `icon`: `SbIconName`. `label`: the button's accessible name, required.
- `variant`: `SbIconButtonVariant`, `ghost` (default, bare) or `secondary` (outlined).
- `disabled`: unavailable.
- Hover, pressed and focus: `foundation/stateLayer.css`.
- Types: `SbIconButtonProps` (`SbIconButton.tsx`).
