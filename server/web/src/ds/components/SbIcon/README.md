# SbIcon

The mockups' stroke icons, in the current text colour. Layer: primitives.

```tsx
<SbIcon name="plus" size="sm" />
<SbIcon name="warning" label={copy.warning} />
```

- `name`: `SbIconName`; the paths are in `paths.ts`.
- `size`: `SbIconSize`, 16, 20 (default) or 24 px.
- `label`: with it the icon is an image with that name; without it, hidden from assistive technology.
- Types: `SbIconProps` (`SbIcon.tsx`).
