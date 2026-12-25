# Props

Names follow `vocabulary.md`. The shared unions are in `src/ds/foundation/types.ts`, the mixins and their resolvers in
`src/ds/foundation/props.ts`.

## Canonical props

If a concept is one of these, no other name is accepted.

| Prop | Purpose | Not |
| --- | --- | --- |
| `variant` | Visual style or emphasis | `type`, `kind`, `appearance`, `mode` |
| `size` | Dimensional step | `scale`; a width limit (`maxWidth`) |
| `tone` | Which colour role a text takes (`SbTone`) | `color="#…"`, `textColor` |
| `direction` / `orientation` | Flex flow of the children / the component's own axis | Interchanging them |
| `disabled`, `loading`, `required`, `readOnly`, `dimmed` | States | `isDisabled`, `enabled` |
| `as` | The element the component renders as | A wrapper to change semantics |

## Mixins

A component extends a mixin and passes its props to the resolver; it never declares these props by hand.

| Mixin | Props | Values | Resolver | Carried by |
| --- | --- | --- | --- | --- |
| `SbPaddingProps` | `p` `px` `py` `pt` `pb` `ps` `pe` | `SbSpacing` | `resolvePadding` | holds slotted content |
| `SbMarginProps` | `m` `mx` `my` `mt` `mb` | `SbSpacing` | `resolveMargin` | placed in layouts |
| `SbLayoutProps` | `direction` `gap` `align` `justify` `wrap` | shared unions | `resolveLayout` | a layout container |
| `SbDimensionProps` | `width` `grow` `maxWidth` | `auto`/`full`; boolean; `none`/`page`/`layer` | `resolveDimension` | needs sizing |

- A side (`pt`) beats an axis (`py`), which beats all (`p`).
- `none` is zero. Setting any layout prop makes the element a flex container.
- `page` is 1200 px, `layer` 26rem.
- Join classes with `cx`.

## Grammar

`[function][region…][bound][Base][target]`, or a standalone state adjective.

| Need | Right | Not |
| --- | --- | --- |
| Overflow of the description | `descriptionOverflow` | `descriptionTruncate` |
| Initial open state, uncontrolled | `defaultOpen` | `initiallyOpen` |
| The embedded badge's tooltip text | `badgeTooltipDescription` | `badgeHint` |
| Padding of a dialog's body | `contentPx` | `bodySpacing` |

A controllable state has three props: `value`, `defaultValue`, `onValueChange` (likewise `open`, `checked`,
`expanded`). A controlled value is never taken without its callback. Other callbacks are `on{Noun}{Event}`.

## Content slots

- `string`: text. The component applies the typography. The app's text arrives here; the component's own words come
  from the catalog (`useSbMessages`, `src/ds/locales/en.ts`).
- `ReactNode`: a free slot. The component still places and spaces it.
- Never `string | ReactNode` on one prop.

## Escape-hatch order

prop → token utility → `className` → `style`. Stop at the first that works. `style` needs a comment saying why nothing
earlier did.

## Documentation

Every component prop has a JSDoc comment with its purpose and `@default`.
