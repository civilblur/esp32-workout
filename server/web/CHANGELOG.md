# Changelog

## Unreleased

### Added

- Design tokens (framework phase 1): colours for both themes, muscle group colours, text, space, type, gradient and
  duration tokens generated from `src/ds/tokens/source.ts`; the Tailwind mapping (`theme.css`); the Saira font;
  `docs/tokens.md`.
- Web scaffold: Vite, React, TypeScript, Tailwind 4, Vitest, ESLint (copy-table rule on `src/app`).
- Framework phase 0: architecture index, vocabulary registry, anti-patterns.
- Layer check (no import up a layer, no cycle inside one) and style check (no raw colours, no scrolling outside
  `SbScroll`), both run with the tests.
