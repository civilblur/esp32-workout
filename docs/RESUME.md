# Resume point

Updated 2026-12-24 ~14:50. Mode: **unattended** (owner 10:50 "stop asking and run unattended"; owner is
occasionally present and talking).

## Where we are

- **Plan 1, firmware base: DONE, on `main` and pushed** (origin github.com/civilblur/esp32-workout; owner 14:55
  "just push"): 2049928..4e0c367.
  Seven tasks + final whole-branch review (opus) + one fix wave, all reviewed clean. Ledger (git-ignored, every
  verdict, deferred minor and ruling): `.superpowers/sdd/2026-12-24-firmware-base/progress.md`.
- On the board (`/dev/cu.usbserial-16`, flashed direct — owner allowed bypassing the queue for small flashes):
  boot screen + log `SIBYL SYSTEM OS V1.1.0`, joins the owner's saved home network, opens HOME (empty five-tab frame,
  S's look), clock syncs by SNTP, no crashes, no network name in the log.
- Host tests 238/238, sim 18 scenarios (`firmware/tools/sim.sh shots` → `firmware/build/sim-shots/`).
- The board still looks like esp32-commute-simple (copied ui_kit: blue accent, its fonts). Owner noticed (14:2x):
  "this looks nothing like the mockups". Told them: the mockup screens and the restyle are plan 3.

## Next step

- Plan 2 (server) EXECUTING in /Users/caw/git/esp32-workout-server (branch server-core; ledger there .superpowers/sdd/2026-12-24-server-core/progress.md).
  Plans 3b `…-firmware-domain.md` (12 tasks) + 3c `…-firmware-screens.md` (11 tasks) written, untracked in the main
  checkout; 3b runs after 3a merges.
- PARALLEL (owner ~16:35 "do you not benefit from 2 more workers?"): plan 2 server being written (→ worktree
  /Users/caw/git/esp32-workout-server, branch server-core), plan 3b being written (…-firmware-domain.md).
- EXECUTING plan 3a (branch firmware-look from 3b3c7e5; 10 tasks; ledger .superpowers/sdd/2026-12-24-firmware-look/progress.md — read it first after a compact/restart).
- Before (~15:40): plan 3a written; UX review (19) + Opus code review (4 blocker/16 important/14 minor:
  `…-firmware-look-review.md`) being folded in by an Opus agent (changelog `…-firmware-look-revision.md`). Then execute.
- Earlier (14:58): writing **plan 3a, firmware look** (`docs/superpowers/plans/2026-12-24-firmware-look.md`): restyle ui_kit +
  frame + setup pages to the mockups, and the dead-code cleanup. A research agent is writing
  `docs/superpowers/plans/2026-12-24-firmware-look-map.md`. Then execute it unattended (subagent-driven), merge to main, push.
  Plan 3b (domain + screens) after.
1. Write **plan 3 (firmware domain) before plan 2 (server)** — proposed to the owner, no objection yet: first task =
   restyle ui_kit to `docs/DESIGN-LANGUAGE.md` (cyan accent #5FD4E6, fonts, spacing, cut corners) + the cleanups
   below; then the mockup screens (HOME dashboard/heat map, ROUTINES, session/set logging with the local journal,
   STATS, MUSIC, SETTINGS incl. a Wi-Fi page). Then plan 2 (server + protocol), plan 4 (sync + pairing), 5 (web), 6 (HA).

## Handover items for the owner (decided provisionally)

- Seed equipment: front squats, bench press, deadlifts seeded as **barbell**, Russian twists bodyweight, shrugs and
  reverse raises dumbbell (from OWNER-ROUTINE's names). Confirm; editable on device/web (E16).
- Keyboard without å ä ö (Keyboard mockup). Calf raises with or without dumbbells.

## Carry into plan 3 (from the firmware-base reviews)

- Prune dead commute code before building on it: ~370 KB unused Chinese fonts, 27 unused copy rows (prune with
  `copy_test`, `make_fonts.sh`, `check_glyphs.py`), `page_stack` + its test's commute keys, main REQUIRES `demo`,
  commute tables in `check_layout.py`/`check_roles.py`, `icons.h` leftovers (duplicate E429, old icon constants),
  unused setup view members, `demo_system_time.h` CONFIG_COMMUTE_DEMO_DATA comment, logbook "SL" comments.
- `device.sh restore` overwrites the journal partition: add a guard before the journal holds sets (P1/Y3).
- Safe start: read-only stores are not enforced yet (`AppPorts::store` kept for it); 30-min retry is unconditional.
- Sim gaps: no sim run for "joined, clock not synced → HOME" (host-tested) or "safe start leaves the radio alone".
- The keyboard has Swedish letters (å ä ö) while the UI is English — owner's call.
- Selected-tab colour is S's blue; design language accent is cyan.

## Carry into plan 4

- `esp_http_client.cpp`: a slow server can stretch a request past its whole-request deadline (per-read timeout);
  enforce an absolute deadline (esp_timer closing the socket) before sync uses HTTP.
- `device_run.py` still waits for S's log lines (`wifi-wait` always skips, test fixtures fake).
- An automated check that the boot log never names a network (today a manual grep).
- The queue job's `--cmd` holds a serial `type` step's text in the local job file (parked: no secrets go through it).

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
- Open questions: (1) log entered weight 8 kg or loaded 8.25 kg; (2) each variant its own place in the routine
  list? (3) proposed E13 exercise short name — still needed now the strip is gone? (4) web dashboard heat map to
  match the new device style (offered).
