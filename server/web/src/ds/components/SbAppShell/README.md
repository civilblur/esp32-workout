# SbAppShell

The app's frame: a 220 px side menu from 900 px, else a 64 px bottom tab bar; the page scrolls between them. Layer:
layouts.

```tsx
<SbAppShell brand={copy.brand} navLabel={copy.mainNav} nav={menu} phoneNav={tabs} foot={device} onNavigate={go}>
  <SbPage title={copy.stats}>…</SbPage>
</SbAppShell>
```

- `brand`, `nav`, `phoneNav` (`SbNavItem`: `key`, `label`, `icon`, `href`, `current`), `navLabel`, `foot` (side menu
  only: medium and phone show it nowhere, so the app puts it on its own page).
- `pill` (`SbPill`): what runs now, in the accent behind a dot, on every page. Wide it is the side menu's first item
  over a divider (in the rail, dot over its words, which wrap; in the menu layer too), `current` marking it; medium and
  phone it ends the top bar of every `SbPage` without `hidePill`. Without `href` it takes no tap. On a phone, a bar with
  a back link or an action shows `shortLabel` in its place.
- `onNavigate`: a plain click on a menu item, a tab, or an `SbPage`'s back link or breadcrumb. `preventDefault` routes
  in the app; a modified click stays the browser's.
- `viewportRef`: the element that scrolls the page (the document does not).
- It gives everything inside its width: `useSbWidth` (tables stack, layers fill the phone) and the `sb-shell` CSS
  container (cards and rows pad by it).
- Landmarks: `nav`, `main`. The side menu comes before the page in the focus order, the tab bar after it.
- Types: `SbAppShellProps`, `SbNavItem` (`SbAppShell.tsx`).

## Menu rail

From 900 to 1279 px of the shell's own width (`@container sb-shell`), the side menu folds to a 96 px rail: each
item's icon over its label at the tab bar's 12 px (the word seen is the link's name), the
brand and the foot hidden. Its MENU button (`shell.openMenu`) opens the side menu itself as an `SbLayer` with
`side="start"` (`shell.menu` its title); picking an item closes it. When the menu marker is placed by a resize
(`data-instant`) it moves at once.
