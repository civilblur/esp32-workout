# SbSelect

One of a list, in a field: the field shows the chosen option and opens the list. Layer: composites.

```tsx
<SbField label={copy.primary}>
  <SbSelect value={primary} onValueChange={setPrimary} options={groups} />
</SbField>
```

- Inside `SbField`, which names it (`role="combobox"`, the label) and describes it. Controlled: `value`,
  `onValueChange`; `options`: `SbOptionItem[]` (`disabled`; `start`, a free slot before the label, an icon, shown in
  the row and, chosen, in the field).
- From 600 px the list is a popover under the field (over it where there is more room above), as wide as the field, at
  least 14rem, or as its longest label needs on one line, in the top layer so no scroller or layer cuts it; past eight
  rows it scrolls. On a phone it is a sheet: a modal layer 12 px from every edge, the field's label and × in its
  header, 56 px rows.
- The list box pattern: on the field ↓, ↑, Enter, Space or a letter open it; in the list ↓ ↑ (past an unavailable
  option), Home, End and typed letters move (a space while typing is part of the word), Enter or Space picks and
  closes, Escape closes. A press outside closes the popover (the focus goes to what was pressed, or back to the field
  when that takes none), Tab closes it and goes on from the field; × or the back gesture closes the sheet. The focus
  comes back to the field. The chosen option is `aria-selected`, the moved-to one `aria-activedescendant` and has the pressed fill.
- `name`: a hidden input sends the value with a form. `disabled`: it opens nothing.
- Motion: the popover fades in (only with `prefers-reduced-motion: no-preference`); the sheet moves as every layer.
- Placement: `place.ts`. Types: `SbSelectProps` (`SbSelect.tsx`), `SbOptionItem` (`SbField`).
