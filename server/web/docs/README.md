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

## Offline

Plain HTTP on the local network is the normal case (owner 2026-12-30); HTTPS is an extra. What works without the
server, and what plain HTTP takes away:

| | HTTPS (or `localhost`) | Plain HTTP |
| --- | --- | --- |
| The open page | Works from the replica: the session page logs sets into the web outbox; Dashboard and Stats show the replica's own stats (`model/localStats.ts`) while the stats routes fail; session detail reads the replica. | The same. |
| A reload or a fresh open without the server | The service worker serves the app (it precaches only `/` and `/index.html`, and the second load fills the script and style cache, so it works offline from the third load, and again only after one more online load following an update). The reload question (below) is dropped only once the worker's cache holds the page and the scripts and styles it loaded (`checkOfflineShell`). | **Not possible**: no service worker, so the browser shows its own error page until the server is back. The data is not lost (IndexedDB keeps the outbox), but the app can't open. While writes wait, the browser asks before a reload or a close, and the offline banner says to keep the page open until they are sent. |
| Keeping unsent sets | IndexedDB, and `navigator.storage.persist()` asks the browser not to evict it. | IndexedDB only, best effort: `navigator.storage` is missing, so the browser may clear it under storage pressure, **unsent sets included**, and there is no second copy (walk F06: limit accepted, no `localStorage` mirror). Rare on a phone with room. The banner shows how many records wait (`N waiting on this browser`): send them (be back on the server's network) before the phone runs short of space. |
| The screen during a session | Screen wake lock. | None: the screen follows the phone's own timeout (owner 2026-12-30: a web app is not expected to keep the screen on). |
| Editor saves (Settings, exercises, routines, equipment) | Server first: with no answer the page says "Not saved: offline. Keep this page open and it will save when the server is back.", keeps the draft and saves it once the server answers (`useSaveWhenBack`). | The same. |

The offline banner comes within a moment of the changes stream ending, and goes within 2 s of the server answering
again: a visible tab asks every 2 s while offline, never while hidden (`OFFLINE_PROBE_MS`), and never while its last
ask is still out. The records and stats requests are offline when the reply's headers take more than 8 s
(`REPLY_TIMEOUT_MS`; a write gets 1 ms more per 16 bytes it uploads, `writeTimeoutMs`), so a server whose address can't
be reached (the phone on another network) shows the banner and "Not saved: offline" instead of a spinner. Once the
headers are in, the body has no limit while bytes keep coming, only 25 s without one (`BODY_STALL_MS`), so a slow but
working link still brings a whole page; and a first sync that fails part way goes on from its last page. Asks made
while one waits join it (`Replica.refresh`), so the return brings one pull, not a backlog. While offline, Dashboard
and Stats ask the server again only once it answers.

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
