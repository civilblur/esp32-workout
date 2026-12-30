# Web ↔ board walk, 2026-12-30

A manual walk of the web app at `9a0f2714` (ui-batch-4 tip, with ui-batch-3 and main `c4db8c8b`). It was done in Orca's
built-in browser at desktop (1280 × 900) and phone (390 × 844, mobile emulation) widths, with the board played over the
real protocol by a script. The findings were written for triage; what fix wave A did with them is under Status.

## Status

Fix wave A (branch `fix-session-offline`): F01, F02, F03, F04, F08, F09, F10, F17 and F18 fixed, each with a test that
failed before.

- **F05: won't fix** (owner, 2026-12-30: a web app is not expected to keep the screen on). The wake lock holds on a
  secure context as before; over plain HTTP nothing keeps the screen on and nothing is said.
- **F06: mitigated, limit documented.** Over plain HTTP the outbox stays in best-effort IndexedDB, which the browser may
  clear under storage pressure; there is no second copy. `server/web/docs/README.md` (Offline) says so plainly, and
  `outbox.test.ts` checks that a durable store with no `navigator.storage` still queues and sends. No `localStorage` mirror (coordinator ruling).

## Setup

- A throwaway `workoutd` (the prebuilt `esp32-workout-ui-batch-4/server/target/debug/workoutd`, web build embedded) on
  `127.0.0.1:18796`, with an empty data folder in the session scratchpad and `WORKOUTD_PUBLIC_URL` set so SEND TEST is
  allowed. It never touched port 8787, the compose volume or `server/.env`. Every process was stopped by its pid at the
  end.
- The board was a Python script (`board.py`, in the scratchpad) that pairs with a code, pushes `session`, `set`,
  `ha_settings`, `trigger` and `settings` records the way the firmware does (`writer`, `seq`, `changed_at_ms`,
  corrections with `corrects`), and pulls with `exclude_writer`.
- **Plain HTTP walk:** the app was opened at `http://127.0.0.1.nip.io:18796`, a public name that resolves to
  127.0.0.1. Chromium does not treat that as a secure context (`isSecureContext` false, no `serviceWorker`, `wakeLock`,
  `clipboard` or `storage.persist`), which is how the owner's phone sees the app on the LAN. To cut only the web off
  while the board could still sync, a small TCP proxy (`:18798` to `:18796`) was stopped and started again.
- **Home Assistant:** the live HA screens were walked in headless Playwright, with `/api/v1/ha*` and the stream's
  `ha_*` frames mocked in the page the way `e2e/ha.spec.ts` does. Those rows are marked **Playwright, mocked HA**. The
  rest was walked by hand in Orca's browser.

## Findings

Severity: blocker / major / minor / polish. "Test" says whether an existing test already catches it.

| ID | Area | Steps to reproduce | Expected | Actual | Severity | Screenshot | Test |
| --- | --- | --- | --- | --- | --- | --- | --- |
| F01 | Session, phone | At phone width (touch), open the session page while a rest runs, so "Tap anywhere to hear the rest alarm." shows. First tap: REPS − (or +). | REPS goes down by 1, and the tap also turns the sound on. | The first tap is lost: REPS stays the same and only the hint goes away. It happened 2 out of 2 times at 390 px with touch, and not at 1280 px with a mouse. In the plain HTTP walk it led to a set being logged as 10 reps instead of 9, with nothing on screen to show the tap had been dropped. A first tap on LOG SET did log. | major | (behavior, no still) | No. `RestBlock.test.tsx` "the tap line shows under the countdown until a tap turns sound on" checks the hint only, not that the tapped control still acts. |
| F02 | Session, set editor | Open a barbell exercise with weight 0 (seeded Deadlifts) and set 80 kg. | A way to get there quickly. The board's stepper repeats while held (`firmware/components/ui_kit/src/ui/stepper.cpp:92`, `LV_EVENT_LONG_PRESSED`). | The web stepper only steps once per tap (0.25 kg). There is no press-and-hold repeat and no typed value (typing into the spinbutton does nothing). 0 → 80 kg takes 320 taps on a phone. On desktop, PageUp (+2.5 kg) is the only shortcut. The same goes for the set correction editor and every other `SbStepper`. | major | (behavior, no still) | No. `SbStepper.test.tsx` has no hold or typed-entry test. |
| F03 | Plain HTTP, offline | At the nip.io address, with the page open, stop the server. Reload the page, or open it fresh. | The app opens from its own copy and shows what it holds (owner: plain HTTP is the normal case). | The browser's "ERR_CONNECTION_REFUSED" page; the app is gone until the server is back. The service worker only registers on a secure context (`src/pwa/register.ts:6`), so on HTTP there is no app shell. No data was lost: the 3 sets waiting in IndexedDB were sent once at the next load. **Owner loses:** opening the app, or getting it back after a reload, while the server or Wi-Fi is down. **Fallback idea:** keep the open tab usable (it is); for a cold load there is no HTTP-only fix. Options: HTTPS through a local reverse proxy with a home CA, or Chrome's `unsafely-treat-insecure-origin-as-secure` flag on the phone for the server's address. Either way, document the limit on the page ("keep this tab open at the gym"). | major | — | No. `register.test.ts` checks that it does not register on HTTP (as designed). |
| F04 | Offline (any origin) | With the page open, cut the server. Open Dashboard, then Stats. | History stays browsable from the replica the page already holds (owner: "the app can run offline essentially for most bits"). | Dashboard: THIS WEEK and TRAINING DAYS are blank. Stats: only the range picker and "Can't reach the server". The SESSIONS list lives in Stats, so no past session or session detail can be reached. LAST SESSION, IN PROGRESS and the session page do work from the replica. **Fallback idea:** work out the week count, training days and the session list from the replica's `session`/`set` records while the stats routes fail. | major | `2026-12-30/offline-http-dashboard-stats-empty.png` | No. |
| F05 | Plain HTTP: Wake Lock | At the nip.io address, open a session on a phone. | The screen stays on during a session, as on a secure context (`useWakeLock`). | `useWakeLock` turns itself off when `isSecureContext` is false (`src/app/pages/session/useWakeLock.ts:8`), and nothing takes its place or tells the user. **Owner loses:** the phone locks during rests, so the countdown and the web's own rest alarm sound (Web Audio) stop being seen or heard. **Fallback idea:** a muted looping inline video (the NoSleep.js trick) while a session runs, or at least a one-line notice on HTTP: "Screen may sleep: raise the phone's screen timeout". | major | — | Partly. `session.spec.ts` "the wake lock request throws nothing" checks only that nothing throws. **Status:** won't fix: owner, a web app is not expected to keep the screen on. |
| F06 | Plain HTTP: storage | At the nip.io address, check `navigator.storage.persist`. | The outbox (unsent sets) is kept for sure (REQUIREMENTS P1, never lose a logged set). | `navigator.storage` is missing on HTTP, so `outbox.ts:335` never asks for persistent storage. The replica and the outbox are "best effort" storage, which the browser may evict under storage pressure, unsent sets included. **Owner loses:** the guarantee that a set logged on the phone offline survives until it is sent. **Fallback idea:** mirror the outbox into `localStorage` too (`sessionMarks.ts` already uses it). Show "N sets only on this browser" more prominently while sets have waited longer than a few minutes. | major | — | No. **Status:** mitigated: limit documented (see Status). |
| F07 | Media bar, trigger buttons (Playwright, mocked HA) | Three triggers (Workout music, Lights down, Fan boost) and a player chosen. Open a routine at 1280 px, then at 390 px. | Every trigger as an icon in the bar, as on the board (owner 2026-12-29: "should also display as icon in the workout bottom row music control"). | 1280 px: only WORKOUT MUSIC (a labelled button); Lights down and Fan boost are inside ⋯, although the bar shows about 390 px of empty space beside the song (the song keeps room for its widest status line). 390 px: only the workout music icon, the others in ⋯. All triggers show as icons only between 600 and 899 px (`layOut.ts`). | major | `2026-12-30/mockedha-desktop-bar-triggers-in-menu.png` | Encoded as is. `ha.spec.ts` "More music controls open…" expects every icon only at 600–899 px. **Partial (fix-web-polish): fixed from 430 px up (430 px: two; 600 px and wider: all three); at 390 px one trigger fits beside the song (its 6rem), the others stay in ⋯. Owner to rule.** |
| F08 | Offline: settings and editors | Cut the web off, then in Settings raise WEEKLY TARGET and SAVE. | Saved on this browser and sent later, like a set; or a clear "saved when back online". | "Not saved. Try again." The draft stays. Only sessions and sets go through the outbox. After reconnecting (and a board change to the same record meanwhile), SAVE gives "This changed elsewhere since you opened it. Your changes are kept: SAVE again to replace it." That conflict handling is correct. | minor | — | No (offline editor save). The conflict path is covered by unit tests. |
| F09 | Sync merge | Cut the web off. The web logs Skull crushers set 2, while the board pushes its own Skull crushers set 2 for the same session. Reconnect. | Two sets numbered 2 and 3, or one marked as a possible duplicate. | Both are kept (nothing lost, which is right), but session detail lists "SET 2" twice, and the session page counts 3 of 3. | minor | `2026-12-30/merge-duplicate-set-2.png` | No. |
| F10 | Session, undo flow | Log the last planned set of an exercise, go to the next exercise, tap the previous exercise in the list, UNDO the last set, then log it again. | It moves on to the next unfinished exercise, as after a normal last set. | It stays on the exercise and offers "SET 4" (past the 3 planned). | minor | — | No. |
| F11 | Exercise REST vs routines | Exercises → Shoulder press: REST 1:30 → 2:00, SAVE. Pull as the board. | The new rest applies in the routines, or the page says the routines keep their own. | The exercise record gets `rest_s` 120, but the seeded Routine A and B items carry `rest_s` 90, so the change reaches no routine. The page says nothing about it. (Check against the design before fixing.) | minor | — | No. |
| F12 | Stats, axis label | Stats at 390 px: the exercise cards' x axis. Also at 1280 px with 4W. | Labels inside the card, years that the range covers. | At 390 px the last label is cut to "202". At 1280 px a range of 7–30 Dec 2026 ends in a "2027" label: the year tick for 1 Jan, inside the current week. | polish | `2026-12-30/stats-phone-year-label-cut.png` | No. |
| F13 | Stats, muscle groups | Log sets this week (ISO week 53), then open Stats. | This week's sets are visible somewhere. | Every row reads "W52 0" until next Monday, because only complete weeks are shown. This is as designed (`MuscleGroups.tsx`), but it reads as broken just after a session. A question for triage. | polish | — | No. |
| F14 | Session detail units | A dumbbell exercise (Bent-over rows, 17.5 kg). | The same unit wording as Stats. | Stats: "KG EACH". Session detail and its editor: "17.5 kg". | polish | — | No. |
| F15 | Plain HTTP: clipboard fallback | At the nip.io address, on a phone: Settings → NEW TOKEN → COPY TOKEN. | Phone wording. | The fallback works (it selects the token), but the line reads "Selected: copy it with Ctrl+C or Cmd+C." on a touch phone. | polish | — | No. |
| F16 | Board ↔ web wording, SEND TEST | Compare the board's Rest alarm on Home Assistant page (prebuilt sim shots `rest_alarm.speakers_two`, `rest_alarm.test_playing`) with the web (Playwright, mocked HA). | The same words. | Board: "Plays on Bedroom and Kitchen…", "Sent to Bedroom and Kitchen". Web: "Plays on Bedroom speaker and Kitchen speaker…", "Playing on Bedroom speaker and Kitchen speaker." | polish | — | No. |
| F17 | Conflict message | See F08: the board changed WEEKLY TARGET to 7 while the web's draft said 6. | It says what the other value is. | It says only "This changed elsewhere…", so the user saves over 7 without seeing it. | polish | — | No. |
| F18 | Offline indication | Cut the server with the session page open. | A quick, clear state. | "Can't reach the server." takes about 10–15 s to appear, and about 15 s to clear after the server is back. Meanwhile the media bar swaps "Log in to Home Assistant first" for the bare player name "Living room speaker", with no state. | polish | — | No. |
| F19 | First account form | Submit FIRST ACCOUNT with an empty user name and password. | Field errors first. | Only "Wrong setup token. It is in the server's log." The server checks the token first (protocol order), so the empty fields are found one submit later. | polish | — | No. |
| F20 | Session detail editor | Open a set to correct it (desktop). | The selected row is marked across its full width. | The selected-row highlight stops before the HIDE column. | polish | — | No. |

Count: blocker 0, major 7 (F01–F07), minor 4 (F08–F11), polish 9 (F12–F20).

### Secure-context features on plain HTTP

The owner's normal case is plain HTTP. Each feature that needs a secure context:

| Feature | On HTTP | What the user loses | Fallback today | Row |
| --- | --- | --- | --- | --- |
| Service worker (app shell) | not registered | opening or reloading the app while offline | none | F03 |
| Wake Lock | off | the screen stays on during a session | none | F05 |
| `navigator.storage.persist` | missing | the outbox is protected from eviction | none | F06 |
| `navigator.clipboard` | missing | one-tap copy of the MCP token and command | the text is selected; works, wording | F15 |
| `crypto.getRandomValues` (ids) | works | — | — | — |
| IndexedDB, `localStorage`, `BroadcastChannel` | work | — | — | — |
| Notifications, `crypto.subtle`, `randomUUID` | not used by the app | — | — | — |

## Owner requests checked against OWNER-NOTES

| Request (OWNER-NOTES date) | Result | How |
| --- | --- | --- |
| STOP TEST, and SEND TEST plays about 3 s (2026-12-29) | Works. The request is `seconds: 3`; STOP TEST is shown for about 3.5 s and stops on every chosen speaker. | Playwright, mocked HA |
| Several alarm speakers chosen with checkboxes (2026-12-29) | Works. Checkboxes in the list; a third is added and saved as `rest_alarm_speakers` plus `rest_alarm_speaker` (first). The board's pushed list of 2 shows on the web, and the web's list is pulled by the board. | Playwright, mocked HA; board script |
| Media bar inside a routine before the first set (2026-12-29) | Works: on a routine not started, at both widths (logged out it shows "Log in to Home Assistant first"). | Orca (logged out), Playwright (connected) |
| "Weight (kg)" labels (2026-12-29) | Web: WEIGHT (KG) in the session form and the correction editor; board sim: WEIGHT (KG), set on two lines. | Orca; prebuilt sim shots |
| HA options grouped by purpose (2026-12-29) | Works. REST ALARM card: NOTIFY ACTION / ALARM SPEAKERS beside the choice. HOME ASSISTANT: MEDIA (player, playback control, volume control, volume level), SCREEN (relative brightness, light's strongest, presence, this screen), TRIGGER BUTTONS. | Orca, Playwright |
| "Relative brightness" and the web's black overlay (2026-12-29) | Works. With "Dim this screen with the light" on, brightness 128/255 gives overlay opacity 0.247, and 26/255 gives 0.681. 255 or light off: none, which is the documented "by day" rule. Taps pass through it. | Playwright, mocked HA |
| Volume level vs Volume control (2026-12-30) | Works. The bar shows the level entity (living room 35 %, then 50 % after its state changed); ArrowUp sends `volume_pct` 36 to the control entity (`media_player.amp`); a change of the control entity's own volume does not move the slider. | Playwright, mocked HA |
| Trigger buttons as icons in the media bar (2026-12-29) | Partly: see F07. | Playwright, mocked HA |
| MCP token creation and revoking in Settings (2026-12-29) | Works. NEW TOKEN (empty name: "Type a name"), token shown once, COPY COMMAND gives COPIED on a secure context, `initialize` + `tools/list` + `log_set` work with it, the set appears live on the open session page, REMOVE asks first, then `/mcp` answers 401. On HTTP the copy falls back to a selection (F15). | Orca + curl |
| CJK in music metadata (2026-12-29) | The web bar draws "夜に駆ける / YOASOBI" correctly. | Playwright, mocked HA |

## Board ↔ web sync over the real protocol

All of these worked. Values, units, order and times matched exactly.

- Pairing: PAIR A DEVICE shows a 6-digit code with a 10:00 countdown. `POST /pair` from the board gives a token, the
  dialog turns into "Paired: Garage board" live, and the side panel shows "Never synced", then "Synced HH:MM" after the
  board's first sync.
- Board → web: a session pushed by the board (Routine A · A1, 6 sets, one corrected by hide plus `corrects`) shows
  exactly on the web: STARTED 18:00, the sets in order with their weights (60, 62.5, 42.5, 17.5 kg) and reps, and the
  correction applied (42.5 × 8, the old 42.5 × 9 gone). Dashboard (1 / 2, LAST SESSION 2 DAYS AGO), Stats (top sets,
  sessions), Consistency and the SESSIONS list agree with the server's stats replies.
- Board → open web page, live: a board set pushed into the web's running session appears at once ("2 of 3 sets"), as
  do HA settings and trigger records, and the side panel's sync time.
- Web → board: a correction on session detail (60 × 7 → 60 × 9) is pulled as a hide of the old set plus a new set with
  `corrects`. Sets logged on the web (session with `day`, `started_at_ms`, `routine_id`, `variant`), an UNDO (a hide),
  Settings (weekly target, rest alarm sound `pulse`, `rest_alarm_stop_s` 30, `ha_rest_alarm` notify) and an exercise's
  rest all reach the board's pull as expected.
- MCP → web: `log_set` joins the running session and shows live.
- Offline (server down, plain HTTP): a set logged, UNDONE and logged again, plus one more set, showed as "3 waiting on
  this browser". After the server came back (and a reload), they were sent once each, nothing doubled or lost (9 set
  records, 7 visible, the same as the board's pull), with their original `logged_at_ms`.
- Web offline while the board syncs (proxy cut): the board's set and settings change were merged on reconnect; see
  F09 and F17 for the rough edges.
- Device REMOVE asks first; the board then gets 401 on `/device`, and the web says "No device paired".
- Changes channel: the web stream updated every open page without a reload.

## Also walked, and working

- First run: FIRST ACCOUNT (wrong token, short password "Password: 6 to 128 characters", then created), straight into
  the dashboard. Log in on a second origin.
- Every page at both widths: Dashboard, Stats (4W/12W, exercise cards, muscle groups, consistency, sessions), Routines
  and a routine editor, Exercises and an exercise editor, Equipment (plates, handles, load a dumbbell), Settings, More
  (phone), session detail with HIDE/UNHIDE and correction.
- A routine end to end on the web: open from NEXT, log three Deadlift sets (80 kg), auto-advance to Shoulder press,
  dumbbell load layer (1 kg entered, 1.25 kg loaded, handle drawn), log, UNDO (the rest falls back to the earlier
  set's), +1 MIN, then history and stats. There is no finish button by design (GLOSSARY "Session": 2 h without a set
  ends it).
- The rest countdown, overtime (+0:47), and the "Tap anywhere to hear the rest alarm." hint.
- Settings → TRAINING / REST ALARM edits with "Unsaved changes" and SAVE.

## Could not walk, and why

- **The owner's LAN address.** Nothing on this Mac reaches its own LAN or tailnet address: curl, node, `workoutd` and
  Orca's browser all hang on `192.168.8.178` and `100.74.205.66`, with or without the sandbox, and the macOS firewall
  is off. The likely cause is macOS Local Network privacy for Orca's process tree. `127.0.0.1.nip.io` stood in for the
  non-secure context.
- **A real Home Assistant login on the web.** `workoutd` refuses a Home Assistant at a loopback address (by design), and
  the LAN fake was unreachable for the reason above. The HA screens were walked in Playwright with HA mocked instead.
  So a real `media_player.play_media` of the 3 s WAV, real speakers and a real light were not exercised.
- **Board sim walks** (`firmware/tools/sim.sh walk`): they need a sim build in this worktree, which the brief ruled
  out. The board wording was compared with the prebuilt sim shots in
  `esp32-workout-ui-batch-4/firmware/build/sim-shots/`. Those were written at 06:28, before the tip commit `9a0f2714`
  (06:35), so the last commit's board changes may be missing from them.
- **A session ending by itself** (2 h without a set): not waited out.
