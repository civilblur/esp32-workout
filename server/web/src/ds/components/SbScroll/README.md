# SbScroll

The only thing that scrolls (the style check enforces it). The native scrollbar with the thumb in the `disabled`
colour. Layer: primitives.

```tsx
<SbScroll viewportRef={list} className="grow">…</SbScroll>
```

- `axis`: `SbScrollAxis`, `y` by default. Give it a bounded height or width.
- `viewportRef`: the scrolling element.
- Keyboard: the browser's own. Where the content holds nothing focusable, pass `tabIndex={0}` and an `aria-label`.
- Types: `SbScrollProps` (`SbScroll.tsx`).
