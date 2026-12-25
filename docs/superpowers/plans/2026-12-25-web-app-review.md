# Plan 5 (web app): pre-flight review

Reviewer: pre-flight review agent, 2026-12-25, unattended (owner away). Plan reviewed:
`2026-12-25-web-app.md` at `ad6cb71` (branch `web-app`). Every finding below has been fixed in the plan itself; the
plan is the source of truth, this file is the changelog.

Checked against: the design spec, REQUIREMENTS, RESUME "Carry into plan 5", OWNER-NOTES, DESIGN-LANGUAGE,
RESPONSIVE.md, the `Web*.dc.html` mockups, `protocol/README.md` and `seed.json`, `server/src` as it is, the device
sources the rulings cite (`firmware/components/…`), the `new-component-framework` skill and the writing-plans
self-review list.

**Totals:** 2 blockers, 11 important, 20 minor. All fixed in the plan.

## What was verified, not just read

- **npm versions (W38):** all 24 exact versions exist in the registry, and the whole set resolves with no peer
  conflict under the installed Node v26.13.1 / npm 11.20.0 (`npm install --package-lock-only --ignore-scripts` in a
  scratch folder). No version change needed.
- **Offline Docker build:** the image stays npm-free; `dist/` is built on the Mac by `docker-build.sh` and is inside
  the Docker context (`Dockerfile.dockerignore` keeps `server/` minus `node_modules`; `.gitignore` keeps `dist/` out of
  git, so the queue job's `npm ci` + build is what makes it). The queue runner is Node itself, so `npm` is on its
  path. rust-embed 8.14.0 (Cargo.lock) supports `#[allow_missing = true]`; mime_guess 2.0.5 answers `.js` as
  `text/javascript`, as `assets_are_served_with_their_type_and_cached_for_good` expects.
- **Token values (Task 6):** every contrast the tests pin holds with the DESIGN-LANGUAGE values (lowest: light
  accent-strong 4.60, light warning 4.99, light yellow group 3.07, light on-accent-container 4.01 ≥ the pinned 4.0);
  `mixHex('#FF6F1F', '#F2F5F7', 0.3)` is `#FB9760`.
- **Test data:** the seed's routines, variants and "used in" strings; `niceTicks`, `scaleX`, `monthTicks`, ISO weeks,
  Stockholm midnight, weekdays of the dated cases; the device limits W27–W29 (`equipment_draft.cpp`,
  `settings_rules.cpp`, `routine_draft.h/.cpp`); the suggestion and dumbbell test counts (18, 9); the device copy for
  the reasons and group names; `TrainingSettings` defaults 2/3/1/120; `other_keys` in `training_settings.cpp`.
- **Server helpers the tasks consume** (`apply_records_in`, `max_change_no`, `server_writer`, `db_id`, `JsonBody`,
  `too_large`, test helpers `TestApp`, `log_session`, `T0`, `W_DEV`, …) all exist with the names used.

## Blockers

| # | Finding | Fix in the plan |
| --- | --- | --- |
| B1 | Task 4's single `tsconfig.json` with `tsc -b` and no `noEmit` writes `.js` files next to every source; one program cannot hold the DOM and WebWorker libs that `sw.ts` needs; TS 6 adds no `@types` by itself, so Node APIs in configs, scripts and file-reading tests would not type; a project with no input yet fails TS18003. | Task 4: Vite-template layout: `tsconfig.json` with references, `tsconfig.app.json` (DOM, `vitest/globals`, `node`), `tsconfig.node.json` (configs, scripts, server harness), each `noEmit` with a `tsBuildInfoFile` and explicit `types`; `tsconfig.sw.json` (WebWorker lib) is added in Task 5 with `sw.ts`. |
| B2 | Every test calls `test`/`expect` without imports, but `vitest.config.ts` had no `globals: true` (all tests would throw); `types: ["@testing-library/jest-dom"]` types Jest's `expect`, not Vitest's. | Task 4: `globals: true`; `test/setup.ts` imports `@testing-library/jest-dom/vitest` (the package's Vitest entry, checked in its `exports`); `types` lists `vitest/globals`. |

## Important

| # | Finding | Fix in the plan |
| --- | --- | --- |
| I1 | Contract: W6 said the web edit "always wins". It wins over every *stored* version; an unpushed device edit competes by its own time when it arrives. The plan never answered "an offline device edit made before a web edit: who wins?" nor pinned it. | W6 rewritten: it is R9 unchanged; an earlier offline device edit loses (counted in `kept`, the device takes the web version on pull), a later one wins; no `set` is ever written by the web, so no logged set is on the losing side. Task 1 adds `offline_device_edit_older_than_the_web_edit_loses` and `later_device_edit_beats_the_web_edit`; Review Focus 2 now covers both directions; owner item added (a device edit can be dropped without a word, Y5's rule). |
| I2 | Hide-only writes (session HIDE/SHOW, DELETE EXERCISE/ROUTINE, removed equipment rows) went through the `{...extra, ...known}` encoders, so a field that did not parse would be written back as its default; a session's `day` is what the server's stats count by (P1-adjacent: a hidden-then-shown session could move or vanish from stats). | W9: every parsed record keeps `raw`; new `hiddenWrite(kind, v, hidden)` (Task 15) sends `raw` untouched; used by Tasks 20, 21, 23, 25b; `sessionWrite` removed; test `hide_keeps_the_stored_data`; Global Constraints and W31 say so; Review Focus 3. |
| I3 | Security: W37 relies on JSON-only bodies against CSRF, but nothing tested it, and `SameSite=Lax` does not separate other ports on the same host (Home Assistant on the same box is same-site). | W37 explains the real guard (`JsonBody`'s 415 + no CORS) and accepts the bodyless `/pairing-codes`/`/logout`; tests `web_write_needs_json` (Task 1) and `password_change_needs_json` (Task 2); Review Focus 5 (with the no-secret-in-bundle check, I7). |
| I4 | Text limits differ from the device: the plan allowed 64-character exercise and routine names; the device holds 40 bytes (`kMaxExerciseNameBytes`, `kMaxRoutineNameBytes`), a 160-byte note, a 30-byte handle name. | New W39 (device limits, UTF-8 bytes via `utf8Length`, Task 15); Tasks 20, 21, 22, 23 validators, copy and tests updated; W27/W29 name the limits. |
| I5 | The device's `set_equipment` resets `dumbbells` (2 for dumbbell, else 1) and clears `handle_id`; the plan had no such rule, so a barbell exercise (stored `dumbbells: 1`) changed to dumbbell on the web would halve its volume (R45) and its dumbbell plan. The routine editor mockup's EQUIPMENT select also names the handle (`Dumbbell, default handle`, `Dumbbell, EZ bar`), as the device's editor does; the plan offered no way to pick a handle on the web. | New W40; Task 20 adds `equipmentOptions`, `setEquipment`, `renameExercise` (the device's derived-short-name rule) with tests; Task 21/22's SELECTED EXERCISE panel edits through them. |
| I6 | DELETE EXERCISE removing the only exercise of a variant (e.g. a variant holding just Russian twists) left an empty variant; W23's cleanup lived in Task 21, after Task 20 needed it. Hidden routines would also have been rewritten. | Task 16 adds `routineRules.ts` (`dropEmptyVariants`, `withoutExercise`) with tests; W23/W24 point to it; DELETE EXERCISE touches visible routines only. |
| I7 | The service worker was a Rollup entry: nothing stopped a shared chunk, and an `import` in `sw.js` breaks a classic worker at run time; it would also register on `localhost` (a secure context) and serve stale dev pages at the checkpoints; old caches were never removed. | W18 and Task 5: classic script importing only from `src/pwa/`; registered only in a production build; `activate` deletes old caches; new `scripts/check-dist.ts` (+ tests) fails the build on an ES import/export in `sw.js` or a test secret (`test-setup-token`, `secret1`, `sibyl_session=`) anywhere in `dist/`; the `build` script runs it. |
| I8 | Mockup mismatches: the stats session log says `UNHIDE` (plan `SHOW`); dumbbell exercises read `KG EACH` (plan had no unit); the wide routine editor's sets, reps and rest are numeric text inputs, not steppers (and `SbField` had no way to label a table cell without a visible label); the dashboard mockup still draws the old dot heat map while DESIGN-LANGUAGE fixes the square one. | W31 and Task 25 copy `unhide 'UNHIDE'`; `CardNumbers.unit` + copy `kg`/`kgEach`; Task 10 `SbField.labelHidden` + test; Task 22 inputs committed through `setItemNumber` with the mockup's aria labels (`Deadlifts sets`), tests rewritten; Task 18 uses `SbHeatMap` squares, owner item added. |
| I9 | Task sizes: Task 22 (list, wide editor, picker, rotation, phone editor and sub-view), Task 24 (training, sounds, devices, pairing, accounts) and Task 25 (cards, detail, muscle groups, consistency, session log) were each several tasks. | Split into 22 / 22b (phone editor), 24 / 24b (devices, pairing, accounts), 25 / 25b (muscle groups, consistency, session log), each with its files, interfaces, tests and commit; file map updated. |
| I10 | Review Focus: five items, but the two failure modes most likely to bite (device-vs-web ordering, a write from another site) were missing, while the rare restored-backup case held a slot. | Rewritten: 1 stale save, 2 device and web edit the same record, 3 the web never rewrites what it did not change, 4 midnight, 5 a write from another site / no secret in bundle or logs. The backup case keeps its test (`new_db_id_resets_the_replica`) as a plain line. |
| I11 | Stale rebase (W8) moved only the base numbers, so a second SAVE would drop keys the other writer had just added. | W8: the draft also takes the fresh record's `extra` and `raw`. |

## Minor

| # | Finding | Fix in the plan |
| --- | --- | --- |
| m1 | `SbLayer` was defined in a Node script and re-exported into the browser source. | Defined in `src/ds/foundation/layers.ts`; the script imports it. |
| m2 | ESLint would lint `dist/`; no per-folder globals. | `ignores`, `globals.browser`/`globals.node`. |
| m3 | Colour tokens are RGB channels, but the scrim carries alpha. | `--sb-opacity-scrim` + `rgb(… / …)` mapping. |
| m4 | "The side weight shows one decimal" would print 3.25 kg as `3.3`. | At least one decimal, two when needed. |
| m5 | Removing the default handle left none (device: the heaviest other becomes default). | W27 + `removeRow` + test. |
| m6 | `hash_password_blocking` could not report a `JoinError`. | Returns `Result<…, ApiError>`. |
| m7 | `change_password`'s check order was unstated. | Order written out (auth, body, limiter, current, new). |
| m8 | `useDeviceStatus.ts` had no hook and no refresh cadence. | `useDeviceStatus()`: at sign-in and with each 60 s refresh. |
| m9 | Login/setup error codes were not mapped to the copy. | Mapping listed; passwords cleared after a failed try. |
| m10 | A save reply with another `db_id` (backup restored mid-save) was not handled. | `Replica.save` resets and reloads. |
| m11 | B1's rows in a test were listed loosely. | Exact seed rows for B1 and B2. |
| m12 | ADD USER layer had no title, button or field copy. | `addUserTitle`, `createUser`, reuse of login copy. |
| m13 | Skill: shells hold no behaviour; `SbListRow` took `onClick`/`href`. | Stated: they only pick the element and pass through. |
| m14 | Skill phase 3's state layer was missing; each element would hand-roll hover/pressed. | `src/ds/foundation/stateLayer.css` in Task 9, shared. |
| m15 | `onUnauthorized` was keyed on the route, so an expired session during a password change read as "Wrong password". | Keyed on code `unauthorized`, any route; test updated. |
| m16 | Task 14 ran `test:server` outside a checkpoint without saying why; the harness could print the server's log. | "Once, to prove the harness"; stderr shown only on a failure. |
| m17 | The picker title for a variant (`ADD EXERCISE TO B1`) had no copy. | `pickExerciseFor`. |
| m18 | No `engines` field; the version check was not recorded. | `engines.node >= 26.13`; W38 notes the resolve check. |
| m19 | The layer test runs before `src/ds/components` exists. | A missing folder is an empty tree. |
| m20 | The device shows a variant of a routine with an empty `short` as `1`, the web (spec default) as `A1`. | Firmware carry added to the plan's end list. |

## Rulings W1–W40 against the spec and the owner's notes

No ruling contradicts the spec or OWNER-NOTES. Noted, not changed:

- **W1** defers the web session (Y11, OWNER-NOTES "The web app is a full stand-in") to plan 5b, the next plan in the
  series. A sequencing call, not a contradiction; the phone cannot log sets away from home until 5b lands.
- **W3** follows the system theme with no switch, where GLOSSARY "Theme" says "the web app has its own". Already an
  owner item.
- **W22** offers the six fixed types plus a stored other one, as the device does (`routine_edit_view_copy.cpp`); R2's
  "user-defined allowed" has no web control yet. Same as the device; left.
- **W6** is consistent with Y5 and R9 once worded as in I1.

New rulings added by the review: **W39** (text limits are the device's) and **W40** (equipment, handle and the
derived short name follow the device's rules).

## Left for the owner

Added to the plan's "Owner items": the square heat map on the dashboard instead of the mockup's dots; the handle
named in the EQUIPMENT select on both editors; the 40-character name cap; an offline device edit made before a web
save of the same exercise or routine is dropped without a word (a logged set never is).
