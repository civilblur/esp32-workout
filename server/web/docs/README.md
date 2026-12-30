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
| `src/api/` | HTTP client, changes stream |
| `src/model/` | Records, replica and its cache, web outbox, server clock, session and other rules |
| `src/app/` | Copy, router, pages (session: `pages/session/`, `pages/sessionDetail/`), app graphics, picture conversion (`pictures/`) |
| `src/pwa/` | The service worker (`sw.ts`, built to `/sw.js`; it imports only from here) and its registration |
| `public/` | Web app manifest and icon |
| `scripts/` | Token generator and checks |
| `test/` | Test setup and the server harness |
| `e2e/` | The end-to-end walk in Playwright, desktop and phone |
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
| Add or change motion | `motion.md`, `../../../docs/DESIGN-LANGUAGE.md` ("Motion (web app)") | `tokens.md` | `src/ds/foundation/motion.*`, the component's `.css` |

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

- Never the chrome-devtools MCP or claude-in-chrome, and never a URL opened in the owner's Chrome or Safari.
  Playwright is allowed, headless or its own window (owner, 2026-12-25).
- Every word on a screen comes from `src/app/copy.ts`; the design system's own words from `src/ds/locales/en.ts`.
- Values come from tokens. No raw hex colour outside `src/ds/tokens/` (checked).
- Only `SbScroll` scrolls (checked).
- An import never points up a layer, and one layer holds no cycle (checked).
- Name from `vocabulary.md`; add a new term there first. Domain terms go into `../../../docs/GLOSSARY.md`.
- Radius 0, no shadows; gradients only as DESIGN-LANGUAGE "Gradients" allows.
- Motion only inside `prefers-reduced-motion: no-preference`, played once when a part appears, only opacity,
  transforms and paint (checked; `motion.md`).
- Controls are at least 44 px; WCAG AA.
- The dependencies are the pinned ones in `package.json`; a new package needs a ruling in the plan.
- Add to `../CHANGELOG.md`.

The showcase is at `/__showcase` under `npm run dev`; a build leaves it out.

Offline: the worker precaches only `/` and `/index.html`, and the second load fills the script and style cache, so
the app works offline from the third load, and again only after one more online load following an update.

## Commands

`npm run dev`, `npm run check` (typecheck, lint, tests), `npm run build` (ends with `scripts/check-dist.ts`), `npm run tokens` (after a token source change).
`npm run test:server` builds `workoutd` and tests the API client against it: its own server on `127.0.0.1:18789` with a temporary data folder, one run at a time.

`npm test` runs in Node (jsdom), where motion is off unless a test turns it on (`setPrefersMotion`). `npm run e2e`
builds the app and `workoutd` and walks it in headless Chromium with Playwright (pinned at `@playwright/test` 1.66.1;
once: `npx playwright install chromium`), at 1280 × 900 and 390 × 844. The walk runs with reduced motion, so its frames
are the end state; `e2e/motion.spec.ts` runs after it, with motion on, and checks that the motion ends there; then
`e2e/session.spec.ts` logs a session on the web (its own account; it also runs the local store suite on IndexedDB in
Chromium, and can run alone with `--no-deps`), and `e2e/layout.spec.ts` checks every page's layout. `e2e/ha.spec.ts` draws the Home Assistant screens (Settings →
HOME ASSISTANT and the media bar, each state) at 390, 768, 1024 and 1280 px on its own server, with Home Assistant
mocked in the page, into `HA_SHOTS_DIR` (else `test-results/ha-shots`). `e2e/mcp.spec.ts` makes an MCP token in
Settings, calls `/mcp` with it in both eras and removes it, at 1280 and 390 px. The run starts
its own servers on `127.0.0.1:18790` to `:18794` with temporary data folders, never the real server's port 8787 or its
Docker volume. Screenshots land in `test-results/screens/<size>/`. What only a layout engine can tell (cut-off text,
gaps) is checked there.
