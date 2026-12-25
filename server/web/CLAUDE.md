# Web app: agent instructions

- Read `docs/README.md` first.
- Browsers (owner, 2026-12-25): never the chrome-devtools MCP or claude-in-chrome, and never open a URL in the
  owner's Chrome or Safari (no `open <url>`). Playwright is allowed, headless or its own window, agents included.
- Unit and component tests run in jsdom (`npm test`). End to end is `npm run e2e`: Playwright, pinned at
  `@playwright/test` 1.66.1, against its own `workoutd` servers on its own ports with temporary data folders, never
  the real server's port 8787 or its Docker volume.
- Every word on a screen comes from the copy table `src/app/copy.ts`; the design system's own words from
  `src/ds/locales/en.ts`.
- Before building a component, look for one in `src/ds/components/` that already does it and configure it.
- Keep default props; pass a prop only when the design deviates.
- Name with the grammar and `docs/vocabulary.md`; register a new term there before using it.
- Update `CHANGELOG.md`.
- `npm run check` and `npm run build` pass before a commit. No new package without a ruling in the plan.
