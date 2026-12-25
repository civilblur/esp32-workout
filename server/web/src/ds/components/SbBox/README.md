# SbBox

Layout only: it replaces every `div`. No background, no line. Layer: primitives.

```tsx
<SbBox as="section" direction="column" gap="md" aria-labelledby="h">…</SbBox>
```

- `as`: `SbBoxElement`; the element's own attributes and `ref` are taken too.
- Mixins: `SbPaddingProps`, `SbMarginProps`, `SbLayoutProps`, `SbDimensionProps` (`src/ds/foundation/props.ts`).
- Types: `SbBoxProps` (`SbBox.tsx`).
