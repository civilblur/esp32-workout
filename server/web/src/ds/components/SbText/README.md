# SbText

All running text: a type role and a tone. Layer: primitives.

```tsx
<SbText as="p" variant="body" tone="description">…</SbText>
```

- `variant` with `size`: `SbTextType` (`resolveText.ts`). `display` needs a `size` and has tabular digits.
- `tone`: `SbTone` (`src/ds/foundation/types.ts`).
- `truncate`: one line with an ellipsis.
- `as`: `SbTextElement`; `htmlFor` and `dateTime` go with `label` and `time`.
- Types: `SbTextProps` (`SbText.tsx`).
