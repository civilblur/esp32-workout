# SbButton

A button with a text. Layer: elements.

```tsx
<SbButton label={copy.save} variant="primary" loading={saving} onClick={save} />
<SbButton label={copy.logIn} type="submit" variant="primary" size="lg" width="full" />
```

- `variant`: `SbButtonVariant`, `secondary` (default, outlined), `primary` (accent fade), `ghost` (bare).
- `size`: `SbButtonSize`, 44 px (default) or 48 px high. `width`: `auto` or `full`.
- In a column, an `auto` button still stretches as any flex child does: give the `SbBox` `align="start"`.
- `iconStart`: an `SbIconName` before the text.
- `loading`: `aria-busy`; clicks and submits are ignored, and the focus stays. `disabled`: unavailable.
- `ariaLabel`: the read-out name where the label is not enough ("Save Routine B").
- Hover, pressed and focus: `foundation/stateLayer.css`.
- Types: `SbButtonProps` (`SbButton.tsx`).
