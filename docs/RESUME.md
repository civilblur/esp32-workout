# Resume point

Updated 2026-12-28: **plan 6c (Home Assistant on the board) and web batch 2 are merged and live**; plan 6d
(real-time sync, merge 5874b88) too.

- **Plan 6c:** merge 35ff12a; smoke count fix c30cd19 (the seed gained `ha_settings`, 26 records). Merge checks: e2e
  119/119, docker + SMOKE OK. Its checkpoint at 970c42f: full host suite, sims dark + light 318 scenarios 0 failed,
  device build, cargo test/clippy/fmt, npm check.
- Board: flashed with c30cd19: 90 s monitor, 0 crashes, `ha: socket auth ok`, `changes channel: open`, clock synced
  (sntp, then server). Memory at 60 s: internal lowest 112059 (floor 100 KB met), PSRAM lowest 3944048. 0 secret-like
  lines.
- **Web batch 2:** merge dc5b46a. The undo menu always opens, with UNDO SET greyed and "No set of this exercise logged
  yet". Desktop Exercises and routine editor panes scroll on their own. `SbSelect` popover (sheet on phone) replaces
  the native selects, with muscle and equipment icons. ALARM STOPS AFTER (`settings.rest_alarm_stop_s`, 5/10/30/Never,
  same word as the board). `HANDLE 1.25 KG` bracket on the web drawing. The screen-may-sleep line is gone. A dumbbell
  button on the session form opens DUMBBELL LOAD. Units in stepper labels (WEIGHT (KG) …).
- Web batch 2 checks: npm check 1336, e2e 123/123, docker + SMOKE OK.
- Server: image `sibyl-workoutd:dc5b46a` runs as `:local`.
- 👉 Owner walk on the board for 6c: rest alarm on Home Assistant (the speaker announces with the chosen TTS voice,
  music pauses and resumes, it stops after ALARM STOPS AFTER), trigger buttons, a notify action, workout music, stats
  in Home Assistant. Plus the 6d walk below (log a set while the server is down).
- 👉 Owner look at web batch 2: the session form has two dumbbell buttons (head and beside WEIGHT), drop one? A tap
  outside does not close DUMBBELL LOAD (× or Escape only). At weight 0, LOADED shows 1.25 without saying the handle
  alone is heavier (open).
- 👉 Owner questions from 6c: (a) with the sleep schedule off, a reminder goes out just after local midnight; a morning
  hour would need a new setting. (b) Undoing a session's only set and logging again counts as a new session, so auto
  workout music runs again. (c) With ALARM STOPS AFTER = Never in an empty room, the screen still goes dark after 30 s
  (presence wins).
- **Plan 6e (Home Assistant on the web) is built and reviewed** on `plan-6e-web-ha`, not merged (see "Plan 6e"
  below); its checkpoint runs next.
- **Next:** board follow-up on branch `board-followups` (handle bracket on the board's drawing; Home Assistant labels
  MEDIA PLAYER / NOTIFY ACTION). Plan 6e on `plan-6e-web-ha` (the server's Home Assistant login from `server/.env`, web
  Settings → HOME ASSISTANT, the media bar per width). Then the final walk and handover.

6d proofs:

- Proof: renaming Routine A on the web reached the board 0.3 s after save.
- Proof: server stopped 11 min; the board's sync backoff grew 60→120→300→900 s, the channel retried every 30 s, opened
  as the server came back and pulled 30 s later.
- 👉 Owner walk: stop the server, log a set on the board, start it again → `SYNCED` within 60 s. Revoking the device
  (expect `closed 4401`, then NOT PAIRED) was not run on the real board because it unpairs it (tests cover it).
- Follow-ups: the smoke script's stream step has never run (`websocat` not installed); server replies are not
  authenticated (TLS, or an HMAC keyed by the pairing token).

Earlier, 2026-12-27: web dumbbell plate motion merged (a8ae668); the real server runs image `sibyl-workoutd:a8ae668`
  (merge checks: npm check 1268, e2e 118/118, docker + SMOKE OK). Plan 5b (logging on the web) merged (58a6b13). Checks on the merge, through the queue: firmware host suite, `cargo test`, `npm run check`
  (1229), `npm run e2e` 116/116 (incl. the offline reload), docker build + SMOKE OK. 👉 Owner walk on the phone over
  `tailscale serve` (HTTPS): log a set, airplane mode on, log another, close the tab, open it, airplane mode off; both
  sets show in Stats once each, the rest alarm sounds, the screen stays on during a rest. Rulings R1–R24, UX1–UX13 in
  the plan-5b report (ledger `.superpowers/sdd/2026-12-25-web-session/`). Dumbbell plate motion (board) merged (b82c650) and flashed: boot to HOME, 0 crashes,
  synced, `ha: socket auth ok`, memory at 30 s internal free 120555 / lowest 118423. 👉 Owner look: a session with a
  dumbbell exercise → DUMBBELL LOAD → tap − and + (ENTERED now steps by loads your plates make; plates slide on and
  off in 300 ms). The web part follows plan 5b (port `ui_kit/dumbbell_motion.cpp` and `find_next_load`; the web's
  `model/dumbbell.ts` has the old quadratic table and `model/records.ts` needs the same record limits).
Before: plan 6b (screen rules: light follow and presence) merged to main (79eb084), pushed.
Before: plan 6a (device Home Assistant core) merged to main; plan 5 merged, board paired, tidy HOME, web e2e and drag
reorder merged.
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
- **Plan 5, the web app: DONE, on main and pushed** (26 tasks + 22b, 24b, 25b; per-task reviews, final opus review,
  one fix wave; plan `docs/superpowers/plans/2026-12-25-web-app.md`, rulings W1–W44; `docs/features/web-app.md`).
  `workoutd` serves a React app (`server/web/`): first account and login, Dashboard, Stats, Routines (+ editor wide and
  phone), Exercises, Equipment, Settings (training, rest alarm, devices and pairing, accounts). Server additions:
  web record writes (never a set; a session only `hidden`), password change, account removal, pairing codes bound to
  the issuing session (W42), stats additions, safe image tags (`:local` only from a clean main). Checks at merge:
  cargo 146, npm 843, real-server tests 9, Docker smoke OK. Seen in Orca's browser at 1280 and 390 with seed data
  (no logged sets: charts with points, heat-map days and the session log not yet seen with data).
- **The real server runs** on the Mac (`docker compose -f server/compose.yaml up -d`, port 8787, volume
  `server_workout-data`) on main's image (web app included, `sibyl-workoutd:local` = cfee7878ccde). Web account
  `owner` exists; its password is in `.superpowers/web-owner-password` (git-ignored; change it in Settings → ACCOUNTS).
- **The board is paired** (2026-12-25): SIBYL-2CA0 is device 1, `sync: pulled 22`, SYNCED after a reboot. Never erase
  NVS, run erase-user-data or journal-init on it now. Not yet proven: a logged set reaching the server, a web edit
  reaching the board. The board stores the Mac's IP: a DHCP reservation for the Mac keeps sync working.

- **Plan 6a, device Home Assistant core: DONE, merged to main** (a175ccc; plan
  `docs/superpowers/plans/2026-12-25-home-assistant.md`, ledger
  `.superpowers/sdd/2026-12-25-home-assistant/progress.md`, rulings R1–R35; `docs/features/home_assistant.md`).
  Copied from NERV OS: the pure models, `HaService` (login, two-factor, session in NVS `home_assistant`, refresh,
  WebSocket with backoff, watches, actions, REST, LOG OUT with revoke, the outgoing allowlist), the ESP-IDF WebSocket,
  HTTP (`ha_http`) and mDNS adapters; our own Home Assistant page and entity picker (mockups reviewed). Security
  rounds S1–S7 built. Wiring (Task 9): PSRAM is the default `std::pmr` resource first in `app_main`; the app reads the
  stored session at once, gives HaService sync's address, starts it at the first link up, never in a safe start
  (`app/service/ha_start.h`, `tests/host/app/ha_start_test.cpp`, D3 test with the server unreachable). The heavy
  checkpoint (host suite, both sim shot runs, `device.sh build`) is the controller's, through the test queue. The
  board steps are not run in this plan run (R10): see "Needs the board (plan 6a)" below.

- **Plan 6b, screen rules: merged to main 79eb084 (tested commit 3d031dd; the merge adds only docs)** (plan
  `docs/superpowers/plans/2026-12-25-home-assistant.md`, ledger
  `.superpowers/sdd/2026-12-25-home-assistant/progress.md`, rulings R1–R19; `docs/features/display.md`). Light follow
  (screen follows a chosen light, off with it at night) and the presence sensor (a vacant room turns the screen off,
  first; Home Assistant down or the sensor unavailable = presence unknown, owner 2026-12-26), with their pages under
  Settings → SCREEN. The sensor, light and reference max are in NVS `display` until 6c's `ha_settings` record: 6c must
  move them, or the owner's picks are lost.
  Proven on 3d031dd: host tests 1055/1055; sim shots 247 scenarios, 0 failed, dark and light; layout check and the
  wake overlay walk pass; `device.sh build` ok (45 % of the app partition free); final whole-branch review and its fix
  wave done; UX review of the mockups and of the built shots, findings fixed.
  Board (runs 3d031dd = main's code): boot ok, 0 crashes, synced, `ha: socket auth ok`, memory above the floor.
  Presence set to `binary_sensor.est_presence_lite_1_occupancy` and seen; light follow's watch ran, light set back to
  None. 👉 Owner walk on the board: leave the room until the screen goes off and come back (it wakes); restart Home
  Assistant (the screen follows the other rules, never "absent"); pick your own light under Settings → SCREEN →
  Light follow and turn it off and on.
  👉 Owner, open (`docs/features/display.md` → "For the owner"): light off turns the screen off only at night?; keep
  the light's last level however long Home Assistant is gone?; with Never, a vacant room goes dark after 30 s?;
  `OFF` / `ON` in capitals on the readout?; auto-dim barely visible at 10 % brightness.

## Plan 6c: merged (35ff12a)

Ledger `.superpowers/sdd/2026-12-25-home-assistant/progress.md` (rulings R23–R55); `docs/features/music.md`,
`triggers.md`, `home_assistant.md`, `display.md`. The first start moves 6b's presence sensor, light and reference max from NVS `display` into the
`ha_settings` record (never erased from NVS).

On this board never erase NVS, run `erase-user-data` or `journal-init`, or log Home Assistant out.

Owner proofs, on the board:

👉 Settings → HOME ASSISTANT → `Media player`: pick your player, then play from MUSIC.
👉 Settings → HOME ASSISTANT → `Trigger buttons`: add the button that runs your workout playlist script, turn its
`Workout music` on, and run it from the session screen.
👉 Settings → HOME ASSISTANT → `Notify action`: pick the notify action.
👉 `Rest alarm on Home Assistant`: pick NOTIFY or SPEAKER (with a voice) and tap SEND TEST.
👉 Server down (D3): stop it yourself (`docker compose -f server/compose.yaml stop workoutd`), check that music, the
triggers and the screen still work, then `docker compose -f server/compose.yaml start workoutd`.

For plan 6e:

- The rest alarm on Home Assistant's choice and voice (`ha_settings.ha_rest_alarm`, `ha_rest_alarm_voice`).
- `triggers.md` → "For the web app".

👉 Owner, open: auto workout music is not retried when Home Assistant is down at the first set (keep?).

## Plan 6e: built and reviewed on `plan-6e-web-ha`, not merged

The web app's Home Assistant through the server's own login: login with two-factor or the env login, the connection
task, pickers and trigger buttons, live state, Settings → HOME ASSISTANT, the media bar.
`docs/features/web-home-assistant.md`; rulings in the ledger `.superpowers/sdd/2026-12-25-home-assistant/progress.md`.
Worktree `/Users/caw/git/esp32-workout/esp32-workout-6e-2`.

Next: the checkpoint (server checks, web checks with `npm run e2e` logged out of Home Assistant, the screenshot pass of
`e2e/ha.spec.ts` with its UX review, the smoke test), merge to main, the image (`server/tools/docker-build.sh` on a
clean main), restart the real server.

👉 Owner, after the merge and the restart: in the web app, Settings → HOME ASSISTANT, log in with the IP address URL
(two-factor if set); pick the media player; play/pause from the Dashboard's media bar (a window at least 1280 px wide;
on a phone or tablet the bar shows in a session); run the workout music trigger; log out. If `server/.env` holds the
login, the page says it is from the server's settings: there is nothing to log in or out. Then
`docker compose -f server/compose.yaml logs workoutd | grep -i -E 'token|password'` → nothing.

## Needs the board (plan 6a)

Run on the board 2026-12-26 (merge 26d18ed, V6.0.0; the flash wrote bootloader, partition table, otadata and app;
NVS and journal untouched):

- Done: flash, `monitor 60`: boot to HOME at 13.4 s, 0 crashes, sync pulled (cursor 42), clock synced. No `ha:`
  lines: this board has no Home Assistant session yet. Memory at 30 s: internal free 124563, lowest 119571 (above
  the floor, but without Home Assistant connected).
- Done: the secrets check's greps 1 and 2 on that log print nothing (grep 3 needs the owner's password).
- Done: mDNS FIND (Settings → Home Assistant → FIND, no login): `ha_mdns: discovered <host>:8123`, 0 crashes, internal
  free unchanged after the search (mDNS freed). App partition 47% free with the adapters linked.
- Done after the owner's login (2026-12-26, V6.0.0, `monitor 60`, reset by opening the port): `ha: socket auth ok`
  8.6 s after power-on, 0 crashes, sync `pulled 0, cursor 42`, clock synced, `boot: home` at 15.4 s. Memory at 30 s
  with Home Assistant connected: internal free 121347, lowest 116459 (floor 100 KB / 90 KB met). The secrets check's
  greps 1 and 2 count 0.
- Still needs the owner: grep 3 (the typed password). A substitute for password, code and token fields counts 0; it
  does not replace grep 3.
- Socket checks: a real connect (`websocket_client: Started`, `ws: socket open`, auth ok) passed; the log does not
  name the URL's scheme. Not observed: the close code (a reset logs no close; needs the server to close the socket
  while the log is read). Not observable without a fake server: a refused upgrade, a 3xx upgrade → refused.

The steps:

- `firmware/tools/device.sh flash`, then `firmware/tools/device.sh monitor 60`: boot to HOME, 0 crashes, `Synced`
  (no Home Assistant session yet on this board).
- 👉 Owner: on the board, Settings → Home Assistant → FIND or type the URL, log in (with two-factor if set); the row
  shows the host and `Connected`.
- After the login: `LOG="$(mktemp)" && firmware/tools/device.sh monitor 60 > "$LOG"` (it resets the board; the log
  stays out of the repo): `ha: socket auth ok` seen, 0 crashes, and the memory line at 30 s meets the floor (internal
  free ≥ 100 KB, lowest ≥ 90 KB) with Home Assistant connected. The same log gets the secrets check: the three greps in
  `docs/features/home_assistant.md` → "The serial check for secrets" print nothing, nothing and 0 (the safe lines that
  name "token" or "password" are left out; token-shaped values; the password the owner typed); then `rm -f "$LOG"`.
- From 6a-5's review (⚠️): a real `ws://` connect; the close code on a close; a refused upgrade; a 3xx upgrade →
  refused (`on_upgrade_refused`), never followed; mDNS FIND on the LAN; the app partition's free space with the
  adapters linked.

## Done 2026-12-25 after plan 5

- **Tidy HOME: on main and pushed** (merge 7082d48). THIS WEEK is the one big number, LAST SESSION beside it, the
  heat map runs to the right edge (as many weeks as fit, a first month too narrow for its name is dropped), NEXT is one
  72 px split bar (no muscle icons, no word buttons; OTHER ROUTINE is a small chevron part). Reviewed (opus) + one
  fix wave + scoped re-review. Checks: host 727/727, sim shots dark + light 154/154, device build ok. On the board as
  **V4.1.0**: 0 crashes, journal ok, `boot: home`, Synced (NVS untouched).
- **Web e2e: on main and pushed** (merge f85a07d). `npm run e2e` in server/web: Playwright 1.66.1, own workoutd on
  its own ports, 18/18 at 1280 and 390. Phone fixes: REST gap, page header no longer cuts text, long routine names and
  short back labels fit the top bar. `server/web/CLAUDE.md` allows Playwright. npm check 843.

- **Drag and drop reorder: on main and pushed** (owner asked "make reorder drag and drop instead, for exercises").
  Board (merge 0b69647): REORDER mode shows a drag handle per row; press the handle (or long-press the row) to lift,
  the others slide to open the gap, edge auto-scroll within the row's own list, release drops; one drag per list; no
  handle on a one-row list. Host 748, sims 159×2. On the board as **V4.2.1** (boot home, Synced). Web (merge 6284311):
  one pointer drag (mouse, touch, pen) for the wide and phone editors; arrow keys on the handle; phone REORDER has
  screen-reader-only Move up / Move down (controller's ruling, reversible). npm check 860, e2e 22/22. Server restarted
  on image 488d94d1. Each reviewed (opus), one fix wave, scoped re-review.

- **Web Dashboard as the board's HOME: on main and pushed** (merge 7da71c1): THIS WEEK the big number, LAST
  SESSION beside it, wide heat map, NEXT / IN PROGRESS as one slim bar (no muscle icons); OTHER ROUTINE waits for
  plan 5b (nothing to start on the web yet). Drag follow-ups: the lifted row keeps up during auto-scroll; the
  screen-reader Move up / Move down are out of the Tab order. npm check 871, e2e 24/24.

- **Exercise steps (STEPS): on main and pushed** (merge 77c756c; owner: "add description on how to perform each
  exercise"). New optional exercise field, one step per line, 600 bytes; seed revision 1 gives all 15 seeded exercises
  steps; web Exercises page, routine editor panel and phone sub-view edit it and name characters the board cannot
  draw; the board shows it in a HOW TO layer from the session screen and the exercise editor (drawn in 119 ms on the
  board). Deploy order: restart the server with the new image before or with a flash.
- **Firmware follow-ups: on main and pushed** (merge 468e7b5): LAST SESSION on a heat-map month, the split bar's own
  spacing role, storage notices that say only what holds today, BACK TO SESSION when the routine is gone, REORDER's
  DONE a plain button (SAVE the only filled one), `device_run` types on the number pad and waits for the boot screen.
  On the board (boot home, Synced, steps shown).
- **Plan 6 (Home Assistant) spec and plan: on main** (merge c08eecd): Home Assistant direct on the device; the web app
  through the server's own login; real-time sync (6d). 5 owner questions answered provisionally by the controller
  (light off → screen off only at night; web media bar under NEXT; an Auto-dim page; HA unreachable → keep last values;
  the server's HA login by the login flow): 👉 owner to confirm.

- **Screen settings on the board: on main and pushed** (merge aef9a7a; owner: "there's no brightness adjustment and
  such?"). Settings → SCREEN: Brightness (10–100 %, live), Auto-dim (Dim after, Dim by, Sleep hours only; 60 s fade),
  Screen off after (30 s–120 min or Never), Sleep (Off from / To). NERV OS's screen_schedule rules copied (backlight
  11-bit LEDC at 25 kHz with its curve); a touch on a dark screen only wakes; a session keeps the screen on; rest end
  and new notices wake it outside sleep hours. Device-only settings (NVS `display`). On the board (dc2a24e build).
  Plan 6b adds presence and light follow (above). 👉 Owner question in docs/features/display.md: auto-dim barely
  visible at 10 % brightness (NERV's constants). Weight "chip" renamed "plate" (merge 280c3bb; wire `weight_chip`).

- **Web motion and tablet layout: on main and pushed** (merge 8fe9f7a; owner asked for "more animations … so it
  feels more futuristic", reported the 908 px flicker, the double scroll on a routine, sticky SAVE, and the tablet
  editor stacking far below its list). One-shot calm motion from tokens (stagger, line draws, count-up for stats,
  chart/heat-map draw, hover/focus/press, sliding menu marker, layers); reduced motion = none. Width switch can no
  longer oscillate; one scroll per page; sticky action bars on every editor; at 900–1279 px the side menu is a 96 px
  rail (MENU opens it as a panel) and an editor that cannot sit beside its list opens as a panel from the right.
  Checks on the merged commit: npm 919, e2e 54, Docker smoke OK; real server restarted on it.

## Plan 5b, logging on the web: built on `plan-5b`, not merged

The session page with rest timer, alarm and wake lock, the web outbox and replica cache, start and OTHER ROUTINE from
the dashboard, the session pill, the session detail page with set corrections, picture upload; server time, pictures and
the widened web writes on the server. `docs/features/web-session.md`; plan
`docs/superpowers/plans/2026-12-25-web-session.md`.

Next: the full checks through the test queue, merge to main, the image (`server/tools/docker-build.sh` on a clean main),
restart the real server.

👉 Owner, after the merge and the restart: on the phone over `tailscale serve` (HTTPS), log a set, turn on airplane
mode, log another, close the tab, open it again, turn airplane mode off: both sets in Stats, once each; hear the rest
alarm; the screen stays on during a rest.

Follow-ups from 5b (not started):

- Firmware: the board drops another variant's logged exercise from its list (the web keeps it); its HOME storage notice
  may name the web app (copy `storage_used`, `storage_full`, `storage_unreadable`); it shows no uploaded pictures.
- A refused write has no resend or discard tool.
- The session page's 15 s refresh goes with plan 6d's channel.
- Other open tabs don't leave on another tab's LOG OUT (a `storage` listener would), and a pending logout is retried
  only at the next start or login (not when the server answers again).
- A tab open offline is not closed when the session's end (`expires_at_ms`) passes.
- A hidden session comes back when unsent sets of it go in a later batch than the hide (over 100 waiting, or a 422/413
  split); HIDE then UNHIDE of a set on a hidden session leaves the session counted.
- A store that refuses a write (HIDE, LOG) only logs to the console.

## Follow-ups (not started)

- HOME, from its reviews: LAST SESSION column not aligned to a heat-map column (M2, needs a fixed hero width or a new
  size role); label→item gap on the bar (M4, needs its own spacing role); `home.long_reason` check should measure
  against the column edge, not the main part's (R1); the storage notice stays under LAST SESSION and does not say what
  to do; the session pill says BACK TO SESSION but does nothing when the running session's routine is gone.
- Drag follow-ups (minor): web lifted row lags the pointer one step during auto-scroll; web screen-reader buttons take
  Tab stops at phone width; one fixed 120 ms sleep in a web test; board one-row list's value out of line; a board doc
  line says a refused press "waits". For the owner: DONE and SAVE look alike while changes are unsaved (shared style).
- Sync proven 2026-12-25: a set logged on the board reached the server (that test session is hidden, not counted);
  a web rename of Routine A reached the board and was reverted.

## 👉 Owner: start the web app and pair the board

1. Restart the real server on the new image: `docker compose -f server/compose.yaml up -d` (repo root).
2. Open `http://<Mac's LAN address>:8787` (`ipconfig getifaddr en0`) and make the first account: the setup token is in
   `docker compose -f server/compose.yaml logs workoutd` (`setup token: …`).
3. Settings → DEVICES → PAIR A DEVICE shows a code for 10 minutes. On the board, Settings → Server: type
   `<Mac's LAN address>:8787`, then PAIR and the code.
4. Log a set on the board, leave the session: the status word reads `SYNCED`, and the web Dashboard shows the session.

The curl way below still works if the page can't be reached.

## Pairing by curl (fallback)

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

## 👉 Owner: look at the web app (decided provisionally in plan 5)

- Every page vs its mockup at desktop and phone width, dark and light, with real sessions (Stats charts, heat map,
  session log, the dashboard's NEXT icon at 43 px).
- Copy to word: "An account already exists. Log in.", "Can't load your data.", "Not saved. Try again.",
  "Not deleted. Try again.", "Password changed. Other browsers are logged out.", "That did not work. Try again.",
  "No routines yet"; the one offline banner says "Can't reach the server." on a server error too.
- Account removal: any account can remove any other, the first included, with no password asked (spec Y10/R24/W19).
  Keep, or require the password / protect the first account? Your own account can't be removed.
- Routines: no list mockup (built like the Exercises list); TYPE as a segmented switch; the panel has no NAME field;
  REORDER reads DONE while on; short name capped at 5 characters, a blank one becomes the first letter; rows reorder
  by their drag handle (touch, pen or mouse) on both widths, the phone in REORDER mode with screen-reader-only Move up /
  Move down; try the drag and the phone back button/swipe on a real phone in the routine's sub-view.
- Stats: TOP SET is the latest point, not the heaviest; bodyweight exercises never show NEW BEST (the server marks
  only heavier weights); consistency and the session log count the last N complete weeks plus this one, so they start
  a week before the date line (W44).
- Dashboard: with no training yet the year reads "0 of 51" (weeks before you started count).
- Look: the light theme's faded-button contrasts below AA (pinned in `tokens.test.ts`); hover tint 0.06 has no design
  source; the exercise list's 16 px; the top bar title 18 vs 20 px; the side menu cuts a long user name; the
  calculator's 56 × 56 stepper; same-weight plates merge as on the device.
- Firmware carry: the device's new routine short name is the first word cut to 5 letters, the web's the first letter
  (spec); the device should match.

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
- The dumbbell layer's loads vs your real plates.
- Log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (open question 1 below)
- Boot screen: confirm the glow/red/gradient exception (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
- Safe start: add SHOW LOG once a log viewer exists?

## Carried from plan 2/3b/4 reviews (plan 5 took the web parts; firmware parts remain)

Plan 2's list with file:line: `docs/superpowers/plans/2026-12-24-server-core-final-review.md`. Plan 4 settled its items:
a `db_id` in `/sync` and `/changes`; no device-to-writer binding; a refused record is skipped and counted; 121 monthly
points; the record-id counter is persisted with the sync marks. Still open: a changed seed record under the same id
never reaches an existing database; the device's STATS ALL labels months without the year (the web shows years, W26); a device rewrite of a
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

## Next plans

- Board follow-up (`board-followups`) and plan 6e's checkpoint and merge (`plan-6e-web-ha`, built and reviewed), then
  the final walk and handover (carried notes below).

## Still open from plan 3c Task 10's review (music)

- Measure MUSIC's ring on the board (6c sends real changes only; a position alone moves just the ring and time).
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
