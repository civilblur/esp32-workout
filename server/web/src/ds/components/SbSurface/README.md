# SbSurface (internal)

The visual base under cards, menus and dialogs: line, cut corner, fill. No padding and no layout; put an `SbBox`
inside. Not in the barrel. Layer: primitives.

```tsx
<SbSurface as="section" cut aria-labelledby="h"><SbBox p="md">…</SbBox></SbSurface>
```

- `outline` (on), `cut` (off), `fill`: `SbSurfaceFill`.
- With `cut`, the root is `data-part="frame"` and the content sits in `data-part="face"`; `className` goes to the root.
- Types: `SbSurfaceProps` (`SbSurface.tsx`).
