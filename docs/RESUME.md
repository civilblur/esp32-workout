# Resume point

Updated 2026-12-25, after plan 3c Task 14 (screens on the board).
Mode: **unattended** (owner: "STOP ASKING … GO UNATTENDED JUST PSH";
merge to main + push when a plan is done and reviewed; up to 3 agents; small flash/monitor on
`/dev/cu.usbserial-16` may go direct).

## Where we are

- **Plan 3a, firmware look: DONE, on main and pushed** (3b3c7e5..6e3fac2): SIBYL palette dark+light, Saira type scale,
  outline widgets, mockup keyboard, 32 px status bar + 56 px tab bar, setup pages; reviewed per task + final opus review
  + one fix wave.
- **Plan 2, server core: DONE, on main and pushed** (merge 572aa84): `workoutd` (axum, SQLite), protocol + fixtures,
  seed.json (22 records, re-applied on every start), accounts/setup token/login limiter, pairing, sync, stats (520-week
  cap), backups, offline Docker image (~6 MB) + smoke test; 86 tests. Reviewed per task + final opus review + one fix
  wave. Not deployed yet (owner: `docker compose up` in `server/`, see server/README.md).
- **Plan 3b, firmware domain: DONE, on main and pushed** (b19d2c2; 12 tasks, final review, one fix wave). On the board
  as V2.0.3: power-on boot, 0 crashes, empty journal `ok` in 114 ms, joins, HOME, clock synced.
- **Sibyl boot screen: DONE, on main and pushed** (merged into `firmware-screens`). `journal-init` is done on this
  board.
- **Plan 3c, firmware screens: built on branch `firmware-screens`, not on main** (ROUTINES and editors, STATS,
  SETTINGS with equipment and Wi-Fi, MUSIC over a media port, the 3a/3b carry-overs; `docs/features/`). On the board
  as **V3.0.0**: power-on, 0 crashes, journal `ok`, 0 records, 131 ms, joins, clock synced, HOME; longest main-loop job
  76 ms (first 30 s); journal task 7136 of 8192 B never used.
  **Next: the final review and its one fix wave, then merge to main and push.**
- **Plan 4, firmware sync: under way** in the worktree `/Users/caw/git/esp32-workout-sync`, branch `firmware-sync`
  (tip c40d64e; plan `docs/superpowers/plans/2026-12-24-firmware-sync.md`, progress in that worktree's
  `.superpowers/sdd/`). Tasks 1–3 and 5–10 are done and reviewed (Task 4's `store_pulled` was built early inside
  Task 9; its 121-point pins remain). Tasks 4, 11 and 12 wait for plan 3c's merge into main, then 13 on the board.
  A resuming session continues it there, never restarts it.

## 👉 Owner: look at the board

- Every tab on the board vs the mockups.
- Try the routine and exercise editors and the theme; look at STATS after a few sessions.
- "Shoulder press" on two lines, and LOG drawn grey for 1 s after a set: fine as they are?
- The status word (comes with plan 4, not on the board yet): NOT PAIRED, then SYNC STOPPED, `N WAITING`, OFFLINE,
  SYNCED; the first that applies is shown. OK?
- REMOVE FROM on a routine's last exercise leaves SAVE off: disable REMOVE FROM there instead?
- A deleted exercise with sets, none in the range, stays in the STATS picker (the server drops it). OK?
- With a read-only journal the rest countdown is hidden (fix planned in the final wave).
- Log a real set and reboot: it is still there.
- The rest timer.
- The dumbbell layer's loads vs your real chips.
- Log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (open question 1 below)
- Boot screen: confirm the glow/red/gradient exception (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
- Safe start: add SHOW LOG once a log viewer exists?

## Carry into plan 4 (firmware sync) / plan 5 (web app), from plan 2's and plan 3b's reviews

Full list with file:line: `docs/superpowers/plans/2026-12-24-server-core-final-review.md` (each item says "Route: plan
4/5"). The ones plan 4 must decide: a `db_id` in `/sync` and `/changes` so a device notices a restored backup and
resends (I-4); any paired device may push under another device's writer id (bind device → writer?); a bad record
blocks the outbox (422 `invalid_record` with `index`: skip or park it); monthly series can reach 121 points (size for
it); a changed seed record under the same id never reaches an existing DB; `is_better` can overflow on
`logged_at_ms` = i64::MIN. From plan 3b Task 1's review: after a restart a record id can be handed out again when its line was damaged
(the id counter comes only from replayed records, `journal.cpp:139`); once records are pushed this could overwrite one
on the server — persist the largest acked id counter in `meta.json` with the ack. Rulings in force: plain HTTP on the LAN (remote via Tailscale); the username-existence tell
via limiter eviction accepted; permission hardening stops at 0700/0600 + umask + exact names + no symlinks.

## Carry into plan 3c's final fix wave

- Keep the rest countdown when the journal is read-only (`session/src/ui/session_view_copy.cpp`, a one-line storage
  string).
- MUSIC's play glyph is smaller than the mockup's (needs a new icon font size).
- Build warnings "missing initializer" in `ui_kit/src/ui/point_chart.cpp:148`.

## Open after plan 3c

(Paths under `firmware/components/`.)

- Not measured on the board with real data: journal open time (it does not yield inside one month's file,
  `journal/src/service/journal.cpp:76`), the history timings, STATS, the journal task's stack.
- The boot screen's frame timing while its rings turn is not logged, so not measured.
- Full routing of plan 3b's minors (plan 4 / plan 5 / tools):
  `docs/superpowers/plans/2026-12-24-firmware-domain-final-review.md` ("Triage").
- Plan 3a rulings worth knowing: accented capitals (À É …) may clip ≤3 px at the top in `title` (titles only show the
  app's own English); network names never go in label/button/title roles (they upper-case); a disabled keyboard is
  non-clickable while joining.

## Handover items for the owner (decided provisionally)

- Seed equipment: front squats, bench press, deadlifts seeded as **barbell**, Russian twists bodyweight, shrugs and
  reverse raises dumbbell (from OWNER-ROUTINE's names). Confirm; editable on device/web (E16).
- Keyboard without å ä ö (Keyboard mockup). Calf raises with or without dumbbells.

## Carry into plan 4

- A failed append whose cut also fails can leave the line in the file, so a set logged again is there twice: `journal/src/service/journal.cpp:169-175`.
- A record id can be handed out again after a damaged line (details above): `journal/src/service/journal.cpp:138`.
- `esp_http_client.cpp`: a slow server can stretch a request past its whole-request deadline (per-read timeout);
  enforce an absolute deadline (esp_timer closing the socket) before sync uses HTTP.
- `device_run.py` still waits for S's log lines (`wifi-wait` always skips, test fixtures fake).
- An automated check that the boot log never names a network (today a manual grep).
- The queue job's `--cmd` holds a serial `type` step's text in the local job file (parked: no secrets go through it).

## Carry into plan 6 (Home Assistant), from plan 3c Task 10's review

- MUSIC redraws on every `on_changed`: send real changes only, and measure the ring on the board.
- Titles with glyphs outside the fonts draw blank.

## Carry into plan 5 (web app)

- A device rewrite of a routine drops an item's unknown keys: `routines/src/model/routine_record.cpp:14`.
- A device rewrite of a routine drops items whose ids don't parse: `routines/src/model/routine_record.cpp:114`.

## Toolchain set up 2026-12-24 ~10:30 (owner present, Little Snitch running; macOS firewall off)

- ESP-IDF 5.5.1 own install: `firmware/build/esp/{esp-idf,tools}` (git-ignored); export with
  `IDF_PATH=…/esp-idf IDF_TOOLS_PATH=…/tools . $IDF_PATH/export.sh`. Registry components download fine (probe in
  scratchpad `setup/idfprobe`). ninja via brew. Fonts in `firmware/build/fonts/` (+ Saira variable TTF);
  `npx lv_font_conv@1.5.3` and fontTools work.
- Docker = Colima. Network inside Colima is flaky (Little Snitch vs `limactl`): **build images offline**: `cargo
  vendor` on the Mac, `.cargo/config.toml` source replacement, `docker build --network=none`, Dockerfile
  `cargo build --release --offline` (probe: scratchpad `setup/probe`, worked; container `workout-probe` on
  0.0.0.0:8787 answers locally and on 192.168.8.178). Web: build with npm on the Mac (pnpm shim has no version).
- Unattended limits: the device's first Wi-Fi join needs the owner to type the password on the board.

## Waiting on the owner

- Exercise pictures: all 15 drawn (wireframe, feet-end view for sideways moves). Weakest: russian-twists,
  reverse-raises. Open: calf raises with or without dumbbells.
- Built in 3c as decided provisionally, confirm: unsaved changes and DELETE ROUTINE ask first; the pick lists (add exercise, type, equipment, primary group) were not drawn; the device leaves out short names and the dumbbell count; a variant goes when it is left empty. Web dashboard heat map still in the old dot style.


- Stats audit APPROVED and built: device `Stats.dc.html`, web `WebStats.dc.html` (dashboard now overview only). Device editing built: `RoutineEdit`, `ExerciseEdit`, `Keyboard` (iOS layout as esp32-commute-simple). Audit: `docs/mockups/STATS-AUDIT.md` (findings + assumed stats views).
  Owner asked: audit first, assume the views, then approve before any change.

- Their next mockup feedback (they review the canvas and send notes).
- Open questions: (1) log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (2) each variant its own place in the routine
  list? (3) proposed E13 exercise short name — still needed now the strip is gone? (4) web dashboard heat map to
  match the new device style (offered).
