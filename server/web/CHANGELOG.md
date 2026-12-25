# Changelog

## Unreleased

### Added

- The API client (`src/api`), and `npm run test:server`, which runs it against a real `workoutd`.
- The server serves the build, embedded; PWA manifest, icon and service worker; `scripts/check-dist.ts` fails a
  build whose bundle holds a test secret or the showcase, or whose worker is not a classic script.
- `SbListRow` `truncate` and `size`, `SbReadout` `descriptionTone`. A list row draws a line above the first of its
  list and shows its tag as plain text; its `onClick` gets the click event. A field's control keeps the caller's
  `aria-describedby` and `aria-invalid`.
- Composites: `SbStepper`, `SbSegmented`, `SbLayer`, `SbConfirm`, `SbTable` (with `SbTableColumn`);
  `SbWidthProvider` and `useSbWidth`; `foundation/useModalDialog.ts`.
- Shells: `SbCard`, `SbListRow`, `SbField` (with `SbOptionItem`), `SbReadout`, `SbActionGroup`; the `sb-shell`
  container name.
- Elements: `SbButton`, `SbIconButton`, `SbChip`, `SbRadio`, `SbBadge`; the shared state layer
  (`foundation/stateLayer.css`), the `--sb-opacity-hover` token and the text tone `inherit`. `SbIconButton` draws a
  16 px on-surface icon (`tone`, `iconSize`); the neutral `SbBadge` border is the disabled grey.
- Primitives: `SbBox`, `SbSurface` (internal), `SbScroll`, `SbText`, `SbHeading`, `SbIcon`, `SbDivider`, their
  examples and READMEs, `docs/components.md`. The examples test now fails a component without examples or one missing
  from the barrel.
- Framework foundation: shared types, padding, margin, layout and dimension mixins, `SbProvider` (theme and built-in
  text), the English catalog, the barrel, the development showcase at `/__showcase`, `docs/props.md`, the
  `--sb-width-page` and `--sb-width-layer` tokens. The app renders under the provider, so it follows the light
  preference.
- Design tokens (framework phase 1): colours for both themes, muscle group colours, text, space, type, gradient and
  duration tokens generated from `src/ds/tokens/source.ts`; the Tailwind mapping (`theme.css`); the Saira font;
  `docs/tokens.md`.
- Web scaffold: Vite, React, TypeScript, Tailwind 4, Vitest, ESLint (copy-table rule on `src/app`).
- Framework phase 0: architecture index, vocabulary registry, anti-patterns.
- Layer check (no import up a layer, no cycle inside one) and style check (no raw colours, no scrolling outside
  `SbScroll`), both run with the tests.
