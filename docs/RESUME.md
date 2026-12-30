# Resume point

Updated 2026-12-29: all plans are merged and pushed. The live server and the board both run 11e56f1c.

## For the owner

### Live now

- Server: TRY AGAIN (Settings → HOME ASSISTANT).
- Server: Home Assistant is connected again (since Colima's restart, 2026-12-28 23:23).
- Web: SWITCH USER logs in to Home Assistant as another account than the server's `.env` login; LOG OUT goes back to the
  `.env` login.
- The Home Assistant rest alarm's Speaker plays the rest alarm sound you picked (no voice).
- SEND TEST plays it on the speaker, from the board and the web (`WORKOUTD_PUBLIC_URL` is now set in `server/.env`).
- Board: Settings → SCREEN → Screen rotation (0°, 90°, 180°, 270°).
- Board and server: the reminder takeover. The reminder fills the board's screen until DISMISS. No Home Assistant
  notice, no sound. It waits for the sleep hours and a running session to end; in an empty room the screen stays dark
  until someone comes in.
- ALARM STOPS AFTER offers 5, 10 and 30 s only (Never is gone).
- Home Assistant has four media choices: Media player, Playback control, Volume control and Alarm speaker. An empty one
  uses the media player.

### Web login

👉 User `owner`, password in `.superpowers/web-owner-password` (git-ignored). Change it in Settings → ACCOUNTS.

### Walks

On this board never erase NVS, run `erase-user-data` or `journal-init`, or log Home Assistant out.

Now:

👉 Rotation: turn to each angle and try touch; check the animations stay smooth while turned (dumbbell plates, boot
reticle, rest timer ring); the serial log shows `rotation N: full redraw`.

👉 Speaker: on the board's `Rest alarm on Home Assistant` page pick SPEAKER and tap SEND TEST. The sound (Chime, Pulse,
Bell, Triple beep) plays on the media player, music pauses and resumes, and it stops after ALARM STOPS AFTER or at a tap
on the board.

👉 Sync (6d): stop the server, log a set on the board, start it again → `SYNCED` within 60 s.

👉 Home Assistant in the web app:

- Settings → HOME ASSISTANT says which login is in use; try SWITCH USER, then LOG OUT.
- Pick a media player, play and pause from the media bar, run the workout music trigger. The bar is at the bottom on
  desktop; on a phone or tablet it shows during a workout.
- `docker compose -f server/compose.yaml logs workoutd | grep -ciE 'token|password'` prints 0.

👉 Home Assistant on the board (6c):

- Settings → HOME ASSISTANT → `Media player`: pick your player, then play from MUSIC.
- Settings → HOME ASSISTANT → `Trigger buttons`: add the button that runs your workout playlist script, turn its
  `Workout music` on, and run it from the session screen.
- Settings → HOME ASSISTANT → `Notify action`: pick the notify action; on `Rest alarm on Home Assistant` pick NOTIFY and
  tap SEND TEST.
- Stats show up in Home Assistant.
- Server down (D3): `docker compose -f server/compose.yaml stop workoutd`, check that music, the triggers and the screen
  still work, then `docker compose -f server/compose.yaml start workoutd`.

👉 Screen rules (6b): leave the room until the screen goes off and come back (it wakes); restart Home Assistant (the
screen follows the other rules, never "absent"); pick your own light under Settings → SCREEN → Light follow and turn it
off and on.

👉 Phone, over `tailscale serve` (HTTPS): log a set, turn on airplane mode, log another, close the tab, open it again,
turn airplane mode off. Both sets are in Stats, once each; the rest alarm sounds; the screen stays on during a rest.

👉 Dumbbell: a session with a dumbbell exercise → DUMBBELL LOAD → tap − and + (ENTERED steps by loads your plates make;
plates slide on and off in 300 ms).

👉 Secrets check on the serial log: grep 3 (the password you typed) is still not run
(`docs/features/home_assistant.md` → "The serial check for secrets").

Also now (deployed and flashed 11e56f1c):

👉 Reminder takeover, on a reminder or heads-up day: it shows after the sleep hours (at once with the schedule off);
DISMISS keeps HOME's notice; a restart the same day shows no takeover; an empty room stays dark; it never shows during a
session; no phone notice arrives.

👉 ALARM STOPS AFTER steps through 5, 10 and 30 s.

👉 Media: pick a group as Playback control and the amp as Volume control; pick an Alarm speaker and tap SEND TEST.

### Looks

👉 Web batch 2: the session form has two dumbbell buttons (head and beside WEIGHT), drop one? A tap outside does not
close DUMBBELL LOAD (× or Escape only). At weight 0, LOADED shows 1.25 without saying the handle alone is heavier (open).

👉 Plan 6e (R19): there is no media bar while neither a media player nor a trigger is stored.

👉 Web app, every page vs its mockup at desktop and phone width, dark and light, with real sessions (Stats charts, heat
map, session log, the dashboard's NEXT icon at 43 px).

👉 Board:

- Every tab on the board vs the mockups.
- Try the routine and exercise editors and the theme; look at STATS after a few sessions.
- "Shoulder press" on two lines, and LOG drawn grey for 1 s after a set: fine as they are?
- The status word: NOT PAIRED, then SYNC STOPPED, `N WAITING`, OFFLINE, SYNCED; the first that applies is shown. OK?
- REMOVE FROM on a routine's last exercise leaves SAVE off: disable REMOVE FROM there instead?
- A deleted exercise with sets, none in the range, stays in the STATS picker (the server drops it). OK?
- Log a real set and reboot: it is still there.
- The rest timer.
- The dumbbell layer's loads vs your real plates.
- Boot screen: confirm the glow/red/gradient exception (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
- Safe start: add SHOW LOG once a log viewer exists?
- DONE and SAVE look alike while changes are unsaved (shared style).

### Questions

👉 From 6c: (b) Undoing a session's only set and logging again counts as a new session, so auto workout music runs
again (keep?). (d) Auto workout music is not retried when Home Assistant is down at the first set (keep?).

👉 Screen (`docs/features/display.md` → "For the owner"): light off turns the screen off only at night?; keep the
light's last level however long Home Assistant is gone?; `OFF` / `ON` in capitals on the readout?; auto-dim barely
visible at 10 % brightness (NERV's constants); with Screen off after on Never, a vacant room goes dark after 30 s:
right span?

👉 MCP (`docs/superpowers/specs/2026-12-29-server-slices-and-mcp-design.md` "Owner questions"; built with these
defaults, each in one place, `docs/features/mcp.md`): Q1 only clients with a fixed bearer header (Claude Code), LAN or
Tailscale, no claude.ai connector; Q2 no session start or end tool; Q3 settings read only, equipment not reachable; Q4
every token reads and writes; Q5 no logging for a past day; Q6 the new content checks never refuse a board push. OK?

👉 The device token crosses the home network in plain HTTP. TLS or request signing (HMAC) later, or sync only on the
Wi-Fi network the board was paired on?

👉 Web app (decided provisionally in plan 5):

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

### Picks decided provisionally

- Seed equipment: front squats, bench press, deadlifts seeded as **barbell**, Russian twists bodyweight, shrugs and
  reverse raises dumbbell (from OWNER-ROUTINE's names). Confirm; editable on device/web (E16).
- Keyboard without å ä ö (Keyboard mockup).
- Exercise pictures: all 15 drawn (wireframe, feet-end view for sideways moves). Weakest: russian-twists,
  reverse-raises. Open: calf raises with or without dumbbells.
- Built in 3c as decided provisionally, confirm: unsaved changes and DELETE ROUTINE ask first; the pick lists (add
  exercise, type, equipment, primary group) were not drawn; the device leaves out short names and the dumbbell count; a
  variant goes when it is left empty.
- Plan 6 spec, confirm: light off → screen off only at night; an Auto-dim page; Home Assistant unreachable → keep the
  last values.
- Stats audit: approved and built (`docs/mockups/STATS-AUDIT.md`: findings and assumed stats views).
- Your next mockup feedback (review the canvas and send notes).
- Open questions: (1) log the entered or the loaded dumbbell weight (8 kg or 8.25 kg)? (2) each variant its own place in
  the routine list? (3) proposed E13 exercise short name — still needed now the strip is gone?

## Next plans

- Read-write MCP endpoint (plan `docs/superpowers/plans/2026-12-29-mcp-endpoint.md`, `docs/features/mcp.md`): built
  on branch `mcp-endpoint` (all 14 tasks; ledger `.superpowers/plan2-progress.md`), waiting for the full merge check
  through the shared test queue and the merge. Adds `/mcp`, Settings → MCP TOKENS and the `/api/v1/mcp-tokens` routes;
  the database goes to version 3 (`mcp_tokens`). Deploy: the first start writes `backup/workout-pre-v3-<day>.db`; to
  go back, stop, run `workoutd --downgrade-to 2` with the current image, then build and start the older one
  (`server/README.md` "Back to an older server").

Mode: **unattended** (owner: "STOP ASKING … GO UNATTENDED JUST PSH"; merge to main + push when a plan is done and
reviewed; up to 3 agents; small flash/monitor on `/dev/cu.usbserial-16` may go direct).

## Follow-ups

- Home Assistant watches on the board: send one subscription for a settings change instead of one per changed watch
  (`docs/features/home_assistant.md`).
- Server replies are not authenticated (TLS, or an HMAC keyed by the pairing token).
- The smoke script's stream step has never run (`websocat` not installed).
- Trigger RUNS shows the raw entity id while no option list is loaded (needs a name key in the `trigger` record on board
  and web).
- 6e deferred minors: `tls_untrusted` is detected by text, with no test; a corrupt session file logs on every GET; fsync
  runs on the async runtime; no test for the session check before the 401 retry; `client.rs`, `ha_client.rs` and
  `ha_api.rs` are large; a disabled `SbSelect` shows its value in the description colour.
- Optional copy: rest alarm "No Media player picked. Nothing is sent without one."; a line under the MEDIA PLAYER picker.
- Measure MUSIC's ring on the board (only real changes are sent; a position alone moves just the ring and time).
- MUSIC's play glyph is smaller than the mockup's (needs a new icon font size).
- Titles with glyphs outside the fonts draw blank.
- Board and Home Assistant checks not observed: the socket's close code; a refused upgrade and a 3xx upgrade → refused
  (needs a fake server). Revoking the device (`closed 4401`, then NOT PAIRED) was not run on the real board because it
  unpairs it (tests cover it); the same for a revoke while about 50 records wait.
- Board sync not yet measured: `on_pull_reply` on a first pull (over about 30 ms, move `judge_pull` onto the HTTP
  worker's `on_reply`); the HTTP worker's stack, batch encoding and the journal task's stack during a large push and pull;
  the main loop's lowest free stack while pulls nest.
- Not measured on the board with real data: journal open time (it does not yield inside one month's file,
  `journal/src/service/journal.cpp:76`), the history timings, STATS, the journal task's stack; the boot screen's frame
  timing while its rings turn.
- Firmware: the board drops another variant's logged exercise from its list (the web keeps it); its HOME storage notice
  may name the web app (copy `storage_used`, `storage_full`, `storage_unreadable`); it shows no uploaded pictures; its
  new routine short name is the first word cut to 5 letters, the web's the first letter (spec) and the device should
  match.
- Web: a refused write has no resend or discard tool; other open tabs don't leave on another tab's LOG OUT (a `storage`
  listener would); a pending logout is retried only at the next start or login; a tab open offline is not closed when the
  session's end (`expires_at_ms`) passes; a hidden session comes back when unsent sets of it go in a later batch than the
  hide (over 100 waiting, or a 422/413 split); HIDE then UNHIDE of a set on a hidden session leaves the session counted;
  a store that refuses a write (HIDE, LOG) only logs to the console.
- HOME, from its reviews: LAST SESSION column not aligned to a heat-map column (M2, needs a fixed hero width or a new
  size role); label→item gap on the bar (M4, needs its own spacing role); `home.long_reason` check should measure
  against the column edge, not the main part's (R1); the storage notice stays under LAST SESSION and does not say what
  to do; the session pill says BACK TO SESSION but does nothing when the running session's routine is gone.
- Drag (minor): one fixed 120 ms sleep in a web test; board one-row list's value out of line; a board doc line says a
  refused press "waits".
- Carried from the plan 2/3b/4 reviews (plan 2's list with file:line:
  `docs/superpowers/plans/2026-12-24-server-core-final-review.md`): a changed seed record under the same id never reaches
  an existing database; the device's STATS ALL labels months without the year (the web shows years, W26); a device rewrite
  of a routine drops an item's unknown keys (`routines/src/model/routine_record.cpp:14`) and items whose ids don't parse
  (`:114`). Rulings in force: plain HTTP on the LAN (remote via Tailscale); the username-existence tell via limiter
  eviction accepted; permission hardening stops at 0700/0600 + umask + exact names + no symlinks.
- Carried from plan 4: a clock set back keeps a session running (3b Task 4 m5); `device_run.py`'s Wi-Fi waits still look
  for S's log lines; no automated "no network name in the boot log" check (a manual grep); the queue job's `--cmd` holds a
  serial `type` step's text in the local job file (parked: no secrets go through it); dropping acknowledged months when
  the journal nearly fills is not built (about 10 years of room); a set logged again after a failed append whose cut also
  failed can be there twice (no sync-time dedupe, the owner undoes it by hand); a server that trickles its reply can hold
  the HTTP worker past the 20 s request deadline (the sync service gives up after 60 s).
- Plan 3b's minors, full routing: `docs/superpowers/plans/2026-12-24-firmware-domain-final-review.md` ("Triage").
- Plan 3a rulings worth knowing: accented capitals (À É …) may clip ≤3 px at the top in `title` (titles only show the
  app's own English); network names never go in label/button/title roles (they upper-case); a disabled keyboard is
  non-clickable while joining.

## Merged plans

- 2, server core: 572aa84
- 3a, firmware look: 3b3c7e5..6e3fac2
- 3b, firmware domain: b19d2c2
- 3c, firmware screens: 572c34a
- 4, firmware sync: plan `docs/superpowers/plans/2026-12-24-firmware-sync.md`, `docs/features/sync.md`
- 5, web app: f77075e (`docs/features/web-app.md`)
- 5b, logging on the web: 58a6b13 (`docs/features/web-session.md`)
- 6a, Home Assistant core on the device: a175ccc (`docs/features/home_assistant.md`)
- 6b, screen rules (light follow, presence): 79eb084 (`docs/features/display.md`)
- 6c, Home Assistant on the board: 35ff12a (`docs/features/music.md`, `triggers.md`)
- 6d, real-time sync: 5874b88
- 6e, the web app's Home Assistant through the server: ec496d5; follow-up 9bf7a65 refuses loopback, link-local and other
  non-LAN Home Assistant addresses (LAN ranges stay allowed). `docs/features/web-home-assistant.md`
- Server slices with owners (plan 1 of 2026-12-29): 54539a2f
- Web batch 2 (undo menu, side-by-side panes, custom selects, alarm auto-stop, unit labels): dc5b46a
- Board follow-ups (handle bracket, Media player / Notify action labels): af28df3

Ledger and rulings for plan 6: `.superpowers/sdd/2026-12-25-home-assistant/progress.md`.

## How plan 6e works

The server logs in to Home Assistant with `WORKOUTD_HA_URL` / `WORKOUTD_HA_USERNAME` / `WORKOUTD_HA_PASSWORD` from the
git-ignored `server/.env` (compose `env_file`). Without them, web Settings → HOME ASSISTANT logs in (two-factor if set).

The media bar per width: on a phone in a workout it replaces the tab bar, and back becomes a chevron to HOME; on a
tablet it sits above the tab bar during a workout; on desktop it is always at the bottom. There is no bar while neither
a media player nor a trigger is stored.

Checks at merge: cargo test 324 + clippy + fmt, npm check 1515, e2e 189/189, docker + SMOKE OK; server logs contain no
"token"/"password" lines.

## The real server and the board

- The real server runs on the Mac (`docker compose -f server/compose.yaml up -d`, port 8787, volume
  `server_workout-data`). `server/tools/docker-build.sh` on a clean main builds the image (`:local` only from a clean
  main). Restart the server with a new image before or with a flash.
- The board is paired (SIBYL-2CA0 is device 1). Sync is proven both ways. The board stores the Mac's IP: a DHCP
  reservation for the Mac keeps sync working.
- 6c's first start moved 6b's presence sensor, light and reference max from NVS `display` into the `ha_settings` record
  (never erased from NVS).

## Pairing a board

1. Start the server: `docker compose -f server/compose.yaml up -d` (repo root).
2. Open `http://<Mac's LAN address>:8787` (`ipconfig getifaddr en0`). For a first account, the setup token is in
   `docker compose -f server/compose.yaml logs workoutd` (`setup token: …`; a restart before the account exists makes a
   new one).
3. Settings → DEVICES → PAIR A DEVICE shows a code for 10 minutes. On the board, Settings → Server: type
   `<Mac's LAN address>:8787`, then PAIR and the code.
4. Log a set on the board, leave the session: the status word reads `SYNCED` (it may show `1 WAITING` first), and the web
   Dashboard shows the session.

By curl, if the page can't be reached. The block asks for your name, a password and the setup token, so neither secret
lands in the shell history (don't use `"` or `\` in them):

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
