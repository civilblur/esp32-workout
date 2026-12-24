# Resume point

Updated 2026-12-24 09:25. Mode: **attended** (owner reviewing mockups live, one change at a time).

## Where we are

- Docs written and kept current: `docs/REQUIREMENTS.md` (all Q1–Q10 answered), `docs/GLOSSARY.md`,
  `docs/superpowers/specs/2026-12-24-workout-app-design.md` (draft, not yet approved), `docs/DESIGN-LANGUAGE.md`
  (type scale, spacing, cut corners, muscle icons, running session, close vs back, light-mode cyan),
  `docs/OWNER-ROUTINE.md`, `docs/OWNER-NOTES.md`, `docs/HANDOFF.md`, `ARCHITECTURE.md`, `CLAUDE.md`.
- Decided: firmware C++23 / ESP-IDF 5.5 / LVGL 9.2 (as siblings); server Rust (axum, SQLite) + TS web app; board
  `/dev/cu.usbserial-16` (never touch `-110` or the XIAO `/dev/cu.usbmodem1323201`, mona2's).
- Nothing committed (owner: commit only when asked). No firmware or server code yet.
- `autoCompactWindow: 600000` set in both user settings files (owner asked).

## Mockups (current work)

- Canvas: https://claude.ai/artifact/LpLoMjHwmFT27nkwmwh1L6, slug `a079cb20-3d6c-4b33-8203-c685a99e4573`,
  live version `1798107007-2a61`. Source: `docs/mockups/project/*.dc.html` + `canvas.json`; workers' brief
  `docs/mockups/BRIEF.md`. Update with `publish_files` (mode patch, base_version = live version, only changed files).
- Check every change visually before sending: `sh /private/tmp/claude-501/s/270293357563/scratchpad/preview/build.sh`,
  then Orca tab page `518a2299-1d7e-4866-a9fa-068a9adc7a98`: `orca goto --page <id> --url file://<preview>/<File>.dc.html`,
  `orca screenshot --page <id>`. The local preview can't render `<dc-import>` (grey box). For a tweak state, sed a copy
  with another `"default"` (e.g. `SessionRest.dc.html`, `SessionRestLight.dc.html`). Never an external browser.
- Device screens: Home (heat map by month, 16 weeks, two square states), HomeRunning, SessionSet (list + shared form;
  `state` log/rest; rest block `0:52` + `+1 MIN` above `LOG SET 3`; split `LOG SET` button, undo in its menu; `‹ HOME`, `B1|B2`),
  RestTimer (= SessionSet rest), SessionMenu (= rest + split-button menu open, undo inside), Dumbbell (layer with
  fixed 56 px header: title + ×; DESIGN-LANGUAGE "Close or back" now has three layer kinds), Routines, History, Music, Settings (list rows, inline steppers), 
  LightFollow, Pairing, Light* (light-mode imports), MuscleIcons + MuscleIcon component. Web: Login, Dashboard,
  RoutineEditor, Equipment, Settings.

## In progress at compact (2026-12-24 ~09:10)

- Muscle colours made harsher (owner 09:38: small areas): new hues in DESIGN-LANGUAGE table, helping 50 %, step 2 = 30 %.
- Muscle group colours DONE 2026-12-24 ~09:25: MuscleIcon (solid main, 35 % helping), device Stats muscles bars and
  WebStats muscle rows coloured per group; DESIGN-LANGUAGE "Muscle group colours" (six hues, back view = step 2).
  On canvas `1798104177-38a9`. The `active` prop of MuscleIcon is now unused.
- WebSession + WebSessionPhone on canvas (Y11). Phone (owner, 09:40): exercise list on top (48 px rows, scrolls),
  one fixed form below in thumb reach that shows the picked exercise, as the device's SessionSet. The exercise picture
  on phone still needs a place (the list took the empty band).
- Gradient rule: accent fills are a smooth 45° fade from the top-left corner in px stops (owner rejected top-down, then the 115° two-tone: "not diagonal, not a proper fade").
- Context watcher running for this session (caw-self-compact `watch-context`, automation b7e1f968…; 600k Opus / 300k Sonnet, warns at 85 %). Notices queued to jrn-review dev and music tagger dev terminals (send-when-quiet in scratchpad); jrn-review subdev already started its watcher.
- Auto-compact note: it runs only between turns; keep turns short when the owner sends many mid-turn messages.

## Done 2026-12-24

- Web pages responsive (`docs/mockups/RESPONSIVE.md`): each has a `viewport` tweak and a `Web<Page>Phone.dc.html` board (390 wide) on the web canvas page. Dashboard tidied (3 readouts + device-style heat map). Pairing = DEVICES list + PAIR A DEVICE layer. SAVE everywhere.

- Rest alarm (owner 09:52): device has no speaker; web plays a predefined sound picked in web Settings → TRAINING →
  REST ALARM (select + play button). Web timer shown on new boards WebSessionRest (wide), WebSessionRestPhone,
  WebSessionOverPhone (new `over` state: `+0:08` count-up in accent, +1 MIN hidden). Spec "Rest timer" + S5 updated.
- Note + picture integrated (09:57): component `ExercisePicture.dc.html` (exercise prop: deadlifts, shoulder-press,
  biceps-curls, decline-fly); web RoutineEditor SELECTED EXERCISE has NOTE textarea + PICTURE (built-in, UPLOAD IMAGE);
  device ExerciseEdit has a Note row (keyboard); session HOW TO layer (device `SessionHowTo` board, `howto` tweak;
  web note layer renamed HOW TO with the picture). DESIGN-LANGUAGE "Exercise pictures" added.
- E16 added (owner 10:00): own exercises, create/edit/delete on device + web; owner's exercises seeded by default.
- Exercises page DONE (10:05, owner: "we are soon able to start when the exercises page is ready"): WebExercises
  (wide list + editor; `screen` edit|new|list|confirm), phones WebExercisesPhone (list) + WebExercisesEditPhone;
  device RoutineEdit `state=add` (board RoutineEditAdd): ADD EXERCISE layer with NEW EXERCISE first.
- Drawings DONE (10:10): all 15 in ExercisePicture.dc.html (agent drew 11; I fixed bent-over rows). Board
  ExercisePictures = sheet of all 15. Shrugs drawn from the front (agent's call: side view unreadable). Weakest:
  russian-twists, reverse-raises (close to lateral raises at a glance).
- Mockups complete; owner said "proceed" (10:15) → writing-plans started. Split: one plan per subsystem; plan 1 =
  firmware base (copy from esp32-commute-simple, untangle commute couplings; an Explore agent is mapping it).
  Plan WRITTEN: docs/superpowers/plans/2026-12-24-firmware-base.md (+ copy map …-firmware-base-copy-map.md); Opus 5.6 review DONE (5 blockers + 20, all folded in; plan rewritten 10:45). Host-test archives copied to firmware/build/deps (hash OK). EXECUTING UNATTENDED (owner 10:50 "stop asking"): branch firmware-base, base commit 2049928; superpowers:subagent-driven-development; ledger .superpowers/sdd/2026-12-24-firmware-base/progress.md (read it first after a compact). No .git/ROLE (not orchestrator). Owner: when the plan is written, have a
  reviewer on **Opus 5.6** (Agent model "opus") review it; that model only for the review.
- NEXT: draw the remaining 12 exercise pictures into ExercisePicture (sideways moves from the feet: lateral raises,
  reverse raises); web RoutineEditor phone has no exercise detail view yet.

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

- Exercise pictures: owner PICKED WIREFRAME (09:50). Board (960×540) = wireframe samples + DECLINE FLY drawn from the feet end (proposed: sideways moves — flies, lateral raises, reverse raises — use the feet/front view since the side view hides the swing) next to a side view for comparison. Feet-end view APPROVED (09:55). Next: draw all exercises, add the "Exercise pictures" rules to DESIGN-LANGUAGE, put picture + note into the session and editors.

- Routine editor open questions (worker): ask before leaving with unsaved changes? pick lists (add exercise, type, equipment, primary group) not drawn; device leaves out short names, dumbbell count, removing a variant; DELETE ROUTINE needs a confirm. Web dashboard heat map still in the old dot style.


- Stats audit APPROVED and built: device `Stats.dc.html`, web `WebStats.dc.html` (dashboard now overview only). Device editing built: `RoutineEdit`, `ExerciseEdit`, `Keyboard` (iOS layout as esp32-commute-simple). Audit: `docs/mockups/STATS-AUDIT.md` (findings + assumed stats views).
  Owner asked: audit first, assume the views, then approve before any change.

- Their next mockup feedback (they review the canvas and send notes).
- Open questions: (1) log entered weight 8 kg or loaded 8.25 kg; (2) each variant its own place in the routine
  list? (3) proposed E13 exercise short name — still needed now the strip is gone? (4) web dashboard heat map to
  match the new device style (offered).

## Next step

Answer the owner's next mockup note (UX first, then UI; check in Orca before sending). After the owner approves
the mockups and the design spec: `superpowers:writing-plans`, then the firmware base copied from
esp32-commute-simple and flashed on `/dev/cu.usbserial-16`.

- **Firmware base on the board (2026-12-24 14:00):** flashed `/dev/cu.usbserial-16` (direct, owner allowed; boot version 1.0.0, app 61% free). Boot log: no crash (`crashes in a row 0`), `saved Wi-Fi: NVS network/wifi: none`, Wi-Fi driver up (`SIBYL-2CA0`), `setup step wifi_list`, 6 networks scanned, no join tried. **Owner step: pick the home network and type the password on the board**, then check the log shows the connected line, the clock line and the frame. (The log also showed `setup step wifi_password` at 7 s: a touch on the board, not us.) The queue's flash job failed on a worktree ESP-IDF path; fixed in its own commit.

- Update 14:25: the owner joined the home network; the board now boots with 1 saved network, joins, shows home and syncs the clock (flash 1.0.2, `fix: boot log shows the heading`, `fix: boot log never carries a network name`). The owner step above is done.
