# Resume point

Updated 2026-12-24, after plan 3b's final fix wave. Mode: **unattended** (owner: "STOP ASKING … GO UNATTENDED JUST PSH";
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
- **Next: the Sibyl boot screen** (owner's ask: Psycho-Pass look, Wi-Fi join folded into it). Mockup on the Design
  canvas https://claude.ai/artifact/1AhV9mc49XRd9wKwUDYcow (source `docs/mockups/project/Boot.dc.html`, uncommitted
  until the owner approves). Then plan 3c. `journal-init` is done on this board.
  Next: merge to main and push; then the SIBYL boot screen's own plan and plan 3c (`…-firmware-screens.md`, 11 tasks).

## 👉 Owner: look at the board

- HOME and the session screen on the board vs the mockups.
- Log a real set and reboot: it is still there.
- The rest timer.
- The dumbbell layer's loads vs your real chips.
- Log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (open question 1 below)
- Boot screen: confirm the glow/red/gradient exception (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
- Safe start: add SHOW LOG once a log viewer exists?
- After a saved network fails at boot the device lands on HOME; with no Settings → Wi-Fi page yet, a changed
  router password can't be fixed on the device (for the settings plan).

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

## Carry into plan 3c (screens)

Full routing of plan 3b's open minors (3c / plan 4 / plan 5 / tools), each with file:line:
`docs/superpowers/plans/2026-12-24-firmware-domain-final-review.md` ("Triage"); per-task reviews are git-ignored.
Still open from plan 3a: the open network's "Joining…" row is kept by index (wrong row after a re-scan); no multibyte
UTF-8 case in the `is_wpa_password` tests. Variant tags are inert while LOG is busy but don't turn grey (needs a ui_kit
segmented disabled style).

From plan 3b's reviews (paths under `firmware/components/`):

- Journal open time with real data is unmeasured; it does not yield inside one month's file (`journal/src/service/journal.cpp:76`).
- History cost O(sets × sessions), run every second on the session screen, unmeasured with real data: `session/src/model/session_rules.cpp:41`, `app/src/ui/session_controller.cpp:73` (a whole `make_home_summary`); measure a year of demo history on the board, and the journal task's stack.
- LOG on an unavailable or read-only journal says "Not saved. Try again", which never works: `app/src/ui/session_controller.cpp:380`.
- A safe start can still erase all of NVS (`shared::start_nvs`, `firmware/main/app_main.cpp:330`) while its screen says the settings are saved.
- A partial replay is applied before `open` returns an error: `journal/src/service/journal.cpp:98`.

From plan 3a's reviews:

- 3c: primary button has no pressed look (pressed fill = normal fill; decide); the keyboard upper-cases its own copy
  words outside `shown_text`; `place_in_bar`/`BarPlace` unused; fonts: title clip range in fix_font_metrics.py wider
  than measured, icon fonts' line_height 18/16/12 vs type_tokens 22/20/16, Saira instanced twice for 500/300; sim
  checks: disabled-keyboard check lacks a positive control, the non_latin shot never shows the placeholder glyph,
  `check_names_as_given` not called in 5ghz.back/unusable.retry/offline, boot checks measure "1.2.3" not the shown
  string, duplicated pixel helpers in sim_scenarios_app.cpp, §8 tags a span group by its tallest role.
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
- Routine editor open questions (worker): ask before leaving with unsaved changes? pick lists (add exercise, type, equipment, primary group) not drawn; device leaves out short names, dumbbell count, removing a variant; DELETE ROUTINE needs a confirm. Web dashboard heat map still in the old dot style.


- Stats audit APPROVED and built: device `Stats.dc.html`, web `WebStats.dc.html` (dashboard now overview only). Device editing built: `RoutineEdit`, `ExerciseEdit`, `Keyboard` (iOS layout as esp32-commute-simple). Audit: `docs/mockups/STATS-AUDIT.md` (findings + assumed stats views).
  Owner asked: audit first, assume the views, then approve before any change.

- Their next mockup feedback (they review the canvas and send notes).
- Open questions: (1) log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (2) each variant its own place in the routine
  list? (3) proposed E13 exercise short name — still needed now the strip is gone? (4) web dashboard heat map to
  match the new device style (offered).
