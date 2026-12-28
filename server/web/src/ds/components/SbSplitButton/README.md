# SbSplitButton

A button in two parts (GLOSSARY "Split button"): the main action, and a chevron that opens a small menu of the rarer
actions for the same thing above it. Layer: composites (it holds the menu's open state, focus and keys).

```tsx
<SbSplitButton
  label={copy.session.logSet(3)}
  onClick={logSet}
  menuLabel={copy.session.moreForSet}
  menu={<UndoItem />}
/>
```

- `label` and `onClick`: the main part (`LOG SET 3`). `disabled` turns it off.
- `menuLabel`: the read-out name of the chevron part and of its menu. `menu`: the items, each with `role="menuitem"`;
  the page draws them. An item that cannot act now stays in the menu, `aria-disabled="true"`, greyed, with a
  description that says why (the session's UNDO SET with nothing to undo: "No set of this exercise logged yet"); a
  click on it does nothing and leaves the menu open. `menuDisabled` (the chevron opens nothing) is only for a menu
  with no items at all.
- `coverFrom`: the row above the bar that the open menu must not cut. Where the menu would reach only into it, the menu
  grows to that row's top, solid over all it covers. With `coverFrom` the menu is always the bar's width, past the
  22rem limit below.
- DESIGN-LANGUAGE "Menus": the menu opens above the bar, at its end, at most 22rem wide, and leaves the page visible. A
  tap outside, Escape (the focus goes back to the chevron), the chevron again or a click on an item closes it; Tab
  out of it too. Opening focuses the first item; the arrow keys, Home and End move between them.
- 56 px high, the accent outline and fade, as the mockup's LOG button. Hover, pressed and focus:
  `foundation/stateLayer.css`.
- Types: `SbSplitButtonProps` (`SbSplitButton.tsx`).
