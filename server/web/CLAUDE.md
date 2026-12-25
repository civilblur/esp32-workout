# Web app: agent instructions

- Read `docs/README.md` first.
- Never open a browser (no `open <url>`, devtools, Playwright). Tests run in jsdom only.
- Every word on a screen comes from the copy table `src/app/copy.ts`; the design system's own words from
  `src/ds/locales/en.ts`.
- Before building a component, look for one in `src/ds/components/` that already does it and configure it.
- Keep default props; pass a prop only when the design deviates.
- Name with the grammar and `docs/vocabulary.md`; register a new term there before using it.
- Update `CHANGELOG.md`.
- `npm run check` and `npm run build` pass before a commit. No new package without a ruling in the plan.
