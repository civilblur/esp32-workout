# Anti-patterns

| Temptation | Why wrong | Correct path |
| --- | --- | --- |
| A type role's step meaning another size per role | One text scale | `label-sm` is 14 px because `sm` is |
| A new word for a variant of a concern (`descriptionTruncate`, `fontColor`) | Names stop being derivable | Keep the base, add a segment: `descriptionOverflow`, `colorText` |
| Renaming an embedded component's prop | The reader can't derive it | Chain prefixes onto its own name (`valueTone`) |
| Redeclaring a union its owner exports | The two drift | Import the owner's type (`SbTone`) |
| Hand-writing `padding?`, `margin?`, `width?` | Every component behaves differently | Extend the shared mixin |
| A token without `sb`, or two step vocabularies in one scale | Names stop being derivable | Every token carries `--sb-`; one vocabulary per scale |
| A component reading a source colour | Themes break | Use role tokens only |
| A raw hex colour outside `src/ds/tokens/` | A theme cannot change it | A token (checked) |
| `overflow: auto` or `scroll` outside `SbScroll` | Scrolling differs per screen | Wrap the region in `SbScroll` (checked) |
| A lower layer importing a higher one | The layers stop meaning anything | Move the concern down, or take a slot (checked) |
| A shell with click handlers and selection state | Behaviour belongs to the composite | The shell renders the states it is told |
| One `string \| ReactNode` content prop | Typography is no longer guaranteed | A typed text prop and a separate free slot |
| A word typed into a page (`<p>Save</p>`, `aria-label="Close"`) | Words live in one table | `copy` in `src/app/copy.ts` (JSX text is lint-checked, attributes by review) |
| A radius, a shadow or a new gradient | Not the design language | Cut corners and outlines |
| A new package for a small need | The image builds offline from a fixed list | Write it, or get a ruling in the plan |
