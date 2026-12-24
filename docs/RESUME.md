# Resume point

Updated 2026-12-24 ~14:50. Mode: **unattended** (owner 10:50 "stop asking and run unattended"; owner is
occasionally present and talking).

## Where we are (PAUSED for a session switch, owner ~2026-12-24 evening)

Mode: **unattended** (owner: "STOP ASKING … GO UNATTENDED JUST PSH"; merge to main + push when a plan is done and
reviewed; small flash/monitor on `/dev/cu.usbserial-16` may go direct). Owner asked to pause at a clean point to switch
sessions; no new work started after that.

Executed with superpowers:subagent-driven-development; each lane has a ledger (git-ignored) — **read it first**:
- **Plan 3a, firmware look** — `docs/superpowers/plans/2026-12-24-firmware-look.md`, branch `firmware-look` in this
  checkout; ledger `.superpowers/sdd/2026-12-24-firmware-look/progress.md`. Tasks 1–8 complete and reviewed; Task 9
  (setup pages) committed 3639d93, review was running; Task 10 (flash + docs) was running at the pause (see ledger
  tail). Remaining: finish T9 review (+fixes), T10, final whole-branch review (opus), one fix wave, merge to main, push.
- **Plan 2, server core** — `docs/superpowers/plans/2026-12-24-server-core.md`, worktree
  `/Users/caw/git/esp32-workout-server`, branch `server-core`; ledger
  `/Users/caw/git/esp32-workout-server/.superpowers/sdd/2026-12-24-server-core/progress.md`. Tasks 1–6 complete;
  Task 7 (sync API) committed 8c87bb4, opus review was running; Task 8 (stats) implementer was running. Open: Task 5
  fix round 2 (login limiter eviction — see ledger), Task 9 (config, backup, Docker, smoke test; docker build is a
  heavy run, offline), final review, merge, push. One server implementer at a time in the worktree (ruling).
- **Plans 3b / 3c** (firmware domain + screens) written and committed on firmware-look; 3b's seed ids aligned to the
  server's `protocol/seed.json` (ruling in the plan). Start after 3a merges. 3b Task 12 needs a one-time
  `device.sh journal-init` (old art data in the journal region).
- The board runs plan 1's firmware (V1.1.x) unless Task 10 flashed the new look (ledger says).

## Owner look (plan 3a)

Owner look: the board's frame (status bar, header, tab bar) and setup pages vs the mockups; the refused-password and
TRY AGAIN paths. Flashed 0f58f91 on `/dev/cu.usbserial-16` (2026-12-24): boots, joins the saved network, `app: home`.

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
