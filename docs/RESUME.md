# Resume point

Updated 2026-12-25, after plan 4's last task (on the board).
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
  wave. Running on the Mac since plan 4 (below).
- **Plan 3b, firmware domain: DONE, on main and pushed** (b19d2c2; 12 tasks, final review, one fix wave). On the board
  as V2.0.3: power-on boot, 0 crashes, empty journal `ok` in 114 ms, joins, HOME, clock synced.
- **Sibyl boot screen: DONE, on main and pushed** (merged into `firmware-screens`). `journal-init` is done on this
  board.
- **Plan 3c, firmware screens: DONE, on main and pushed** (572c34a; 14 tasks, final opus review, one fix wave) (ROUTINES and editors, STATS,
  SETTINGS with equipment and Wi-Fi, MUSIC over a media port, the 3a/3b carry-overs; `docs/features/`). On the board
  as **V3.0.2**: power-on, 0 crashes, journal `ok`, 0 records, 125 ms, HOME; longest main-loop job
  77 ms (first 30 s); journal task 7136 of 8192 B never used.
- **Plan 4, firmware sync: DONE, on main and pushed** (13 tasks, final opus review, one fix wave; plan
  `docs/superpowers/plans/2026-12-24-firmware-sync.md`; `docs/features/sync.md`).
  On the board as **V4.0.1**: power-on, 0 crashes, journal `ok`, 0 records, 126 ms, HOME; not paired, so no sync ran.
  Memory at 30 s: internal free 132463 B (lowest 123999); longest main-loop job 83 ms; journal task 7360 of 8192 B
  never used. Server smoke test (with the `db_id` checks) passed.
- **The real server runs** on the Mac (`docker compose -f server/compose.yaml up -d`, port 8787, volume
  `server_workout-data`): empty, no account yet.

## 👉 Owner: pair the board with the server

1. On the Mac, from the repo root, read the setup token: `docker compose -f server/compose.yaml logs workoutd`
   (`setup token: …`; a restart before the account exists makes a new one).
2. Make the account and get a pairing code (the code lasts 10 minutes). The block asks for your name, a password and
   the setup token, so neither secret lands in the shell history (don't use `"` or `\` in them):

   ```
   jar=$(mktemp)
   printf 'Name: '; read -r name
   printf 'Password: '; read -rs password; echo
   printf 'Setup token: '; read -rs token; echo
   printf '{"username":"%s","password":"%s","setup_token":"%s"}' "$name" "$password" "$token" |
     curl -c "$jar" -H 'content-type: application/json' --data-binary @- http://127.0.0.1:8787/api/v1/setup
   curl -b "$jar" -X POST http://127.0.0.1:8787/api/v1/pairing-codes
   rm "$jar"; unset password token
   ```

   Once the account exists, a later code needs `/api/v1/login` with `{"username":…,"password":…}` instead of `/setup`.
3. On the board, Settings → Server: type `<Mac's LAN address>:8787` (`ipconfig getifaddr en0` prints the address), then
   PAIR and the code.
4. Log a set, then leave the session (the session screen has no status bar). The status word reads `SYNCED` (it may
   show `1 WAITING` for a few seconds first), and Settings → Server → Status reads `Synced <time>` with a time at or
   after the set.

After pairing, for the next session:

- Measure `on_pull_reply` on the board during the first pull (`loop …: longest` line or a timed log). If it takes over
  about 30 ms, move `judge_pull` onto the HTTP worker's `on_reply`.
- Also not yet run on the board: the HTTP worker's stack during a real push and pull, batch encoding on the main loop,
  and the journal task's stack while pulled pages are written.
- The main loop's lowest free stack during the first pull (a pull with nothing newer now answers at once, so pulls
  can nest up to ~30 levels on the main loop; post that answer as a job if the stack runs low).
- Revoke the paired device while about 50 records wait: the word must go `NOT PAIRED` (the 401 under a large push).
- Read the first pairing's serial log: no token or `Authorization` line (tags `HTTP_CLIENT`, `HTTP_AUTH`,
  `transport_ws` stay at INFO).

Owner item: the device token crosses the home network in plain HTTP. TLS or request signing (HMAC) later, or sync only
on the Wi-Fi network the board was paired on?

## 👉 Owner: look at the board

- Every tab on the board vs the mockups.
- Try the routine and exercise editors and the theme; look at STATS after a few sessions.
- "Shoulder press" on two lines, and LOG drawn grey for 1 s after a set: fine as they are?
- The status word: NOT PAIRED, then SYNC STOPPED, `N WAITING`, OFFLINE, SYNCED; the first that applies is shown. OK?
- REMOVE FROM on a routine's last exercise leaves SAVE off: disable REMOVE FROM there instead?
- A deleted exercise with sets, none in the range, stays in the STATS picker (the server drops it). OK?
- With a read-only journal the rest countdown is hidden (fix planned in the final wave).
- Log a real set and reboot: it is still there.
- The rest timer.
- The dumbbell layer's loads vs your real chips.
- Log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (open question 1 below)
- Boot screen: confirm the glow/red/gradient exception (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
- Safe start: add SHOW LOG once a log viewer exists?

## Carry into plan 5 (web app), from plan 2's, plan 3b's and plan 4's reviews

Plan 2's list with file:line: `docs/superpowers/plans/2026-12-24-server-core-final-review.md`. Plan 4 settled its items:
a `db_id` in `/sync` and `/changes`; no device-to-writer binding; a refused record is skipped and counted; 121 monthly
points; the record-id counter is persisted with the sync marks. Left for plan 5: a changed seed record under the same id
never reaches an existing database; STATS ALL over many years labels months without the year; a device rewrite of a
routine drops an item's unknown keys (`routines/src/model/routine_record.cpp:14`) and items whose ids don't parse
(`:114`). Rulings in force: plain HTTP on the LAN (remote via Tailscale); the username-existence tell via limiter
eviction accepted; permission hardening stops at 0700/0600 + umask + exact names + no symlinks.

## Carried on from plan 4

- A clock set back keeps a session running (3b Task 4 m5): plan 4 did no clock work.
- Tools: `device_run.py`'s Wi-Fi waits still look for S's log lines; an automated "no network name in the boot log"
  check (today a manual grep).
- The queue job's `--cmd` holds a serial `type` step's text in the local job file (parked: no secrets go through it).
- Dropping acknowledged months when the journal nearly fills is not built (about 10 years of room).
- A set logged again after a failed append whose cut also failed can be there twice; no sync-time dedupe (ruling: two
  identical sets in a row are normal), the owner undoes it by hand.
- A server that trickles its reply can hold the HTTP worker past the 20 s request deadline; the sync service gives up
  after 60 s and drops the late reply.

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

## Carry into plan 6 (Home Assistant), from plan 3c Task 10's review

- MUSIC redraws on every `on_changed`: send real changes only, and measure the ring on the board.
- Titles with glyphs outside the fonts draw blank.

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
