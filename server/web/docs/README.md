# Web app: architecture index

The web app of `workoutd`: React + TypeScript, built with Vite, embedded in the server binary. Its components are
a small design system, prefix `Sb`, token namespace `sb`. Plan: `../../../docs/superpowers/plans/2026-12-25-web-app.md`.

## What lives where

| Folder | Holds |
| --- | --- |
| `src/ds/foundation/` | Layers, shared types, prop mixins, contexts, overlays |
| `src/ds/tokens/` | Token source and generated CSS and values |
| `src/ds/components/SbX/` | One flat folder per component; its layer is declared in `SbX.examples.tsx` |
| `src/ds/locales/` | The design system's own words (`en.ts`) |
| `src/ds/showcase/` | Development-only page rendering every component's examples |
| `src/ds/index.ts` | The barrel: the only entry the app imports |
| `src/api/` | HTTP client |
| `src/model/` | Records, replica and rules |
| `src/app/` | Copy, router, pages, app graphics |
| `src/pwa/` | The service worker (`sw.ts`, built to `/sw.js`; it imports only from here) and its registration |
| `public/` | Web app manifest and icon |
| `scripts/` | Token generator and checks |
| `test/` | Test setup and the server harness |
| `docs/` | These docs |

Folders appear as they get their first file.

## Which doc for which task

| Task | Read first | Then | Folders |
| --- | --- | --- | --- |
| Build a page | `../../../docs/mockups/` (the page's mockup, `RESPONSIVE.md`) | `components.md`, `vocabulary.md`, `anti-patterns.md` | `src/app/`, `src/ds/index.ts` |
| Create a component | `components.md`, `vocabulary.md` (layers, props), `props.md` | `anti-patterns.md` | `src/ds/components/`, `src/ds/index.ts` |
| Add a token | `tokens.md`, `vocabulary.md` (grammar, steps, roles) | `../../../docs/DESIGN-LANGUAGE.md` | `src/ds/tokens/`, `scripts/` |
| Style something | `anti-patterns.md` | `vocabulary.md` | the component's `.css`, `src/ds/tokens/` |
| Build a form | `../../../docs/DESIGN-LANGUAGE.md` ("Saving edits") | `vocabulary.md` | `src/app/`, `src/ds/components/` |

## Bootstrap answers (ruling W3)

| Question | Answer |
| --- | --- |
| Prefix, namespace | `Sb`, `sb` |
| Styling | Tailwind 4 utilities for layout plus one co-located plain `.css` per component; no SCSS |
| Token source | Hand-written from DESIGN-LANGUAGE and the mockups as TypeScript that generates the CSS |
| Themes | Dark and light by `data-theme` on `<html>`, following `prefers-color-scheme` (dark without a preference); no toggle |
| Surfaces | Flat: one background, panels are outlines, no surface levels |
| Headless library | None: native `<dialog>`, radio inputs and `<select>` carry the behaviour |
| Distribution | In-app folder with a barrel |
| Icons | The mockups' own stroke paths, in `SbIcon` |
| Accessibility and language | WCAG AA; English only; the framework's catalog is `src/ds/locales/en.ts` |
| Font | Saira (`@fontsource-variable/saira`), bundled; nothing is fetched at run time |

## Mandatory rules

- Never open a browser. Tests run in Node (jsdom) only.
- Every word on a screen comes from `src/app/copy.ts`; the design system's own words from `src/ds/locales/en.ts`.
- Values come from tokens. No raw hex colour outside `src/ds/tokens/` (checked).
- Only `SbScroll` scrolls (checked).
- An import never points up a layer, and one layer holds no cycle (checked).
- Name from `vocabulary.md`; add a new term there first. Domain terms go into `../../../docs/GLOSSARY.md`.
- Radius 0, no shadows; gradients only as DESIGN-LANGUAGE "Gradients" allows.
- Controls are at least 44 px; WCAG AA.
- The dependencies are the pinned ones in `package.json`; a new package needs a ruling in the plan.
- Add to `../CHANGELOG.md`.

The showcase is at `/__showcase` under `npm run dev`; a build leaves it out.

Offline: the worker precaches only `/` and `/index.html`, and the second load fills the script and style cache, so
the app works offline from the third load, and again only after one more online load following an update.

## Commands

`npm run dev`, `npm run check` (typecheck, lint, tests), `npm run build` (ends with `scripts/check-dist.ts`), `npm run tokens` (after a token source change).
`npm run test:server` builds `workoutd` and tests the API client against it: its own server on `127.0.0.1:18789` with a temporary data folder, one run at a time.
