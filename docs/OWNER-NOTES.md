# Owner's notes

Things the owner has said that every agent working here should know.

- 2026-12-24: The project starts as a monorepo: `firmware/` (device), `server/` (sync target, Docker, local network).
- 2026-12-24: Light mode is a white background, light blue accent, black and white as the primary colours. The vibe is
  Psycho-Pass's interfaces: neo-Japan, but much calmer colours than esp32-music-display (`docs/DESIGN-LANGUAGE.md`).
- 2026-12-24: The owner has two ESP32 boards and a XIAO plugged in; only one is this project's. Ask which before any
  flash. Answered: `/dev/cu.usbserial-16` is this project's board.
- 2026-12-24: The XIAO board is session mona2's board: never write to it (no flash, erase, monitor or reset).
- 2026-12-24: The firmware uses what the sibling projects use: C++23, ESP-IDF 5.5, LVGL 9.2 (asked about Rust, chose
  this). Not Rust on the device.
- 2026-12-24: The server is written in Rust (axum, SQLite).
- 2026-12-24: To open, test or screenshot a web page (mockups, the web app), use Orca's embedded browser through the
  `orca` CLI (`orca-cli` skill), never an external browser.
- 2026-12-25: Clarified: the problem was the chrome-devtools MCP opening Chrome windows outside Orca. Playwright is fine
  (headless or its own window, workers too), and so is Orca's browser through the `orca` CLI.

## Internal name and version (owner, 2026-12-24)

- The app is called **SIBYL SYSTEM OS** internally ("Interally, you can call this app SIBYL SYSTEM OS and add version
  number like how esp32 nerv os did"). As NERV OS (esp32-music-display, owner-decisions "Version" and "About"):
  - On screen `V1.2.3`: capital V, no period. Git tags, if ever, `v1.2.3`.
  - The boot heading shows `SIBYL SYSTEM OS V1.2.3`.
  - Every flash bumps it, worked out by a copy of esp32-music-display's `tools/boot_version.py`: X + 1 when the number
    of slices changed since the last flash, else Y + 1 when the number of source files changed, else Z + 1; the
    first flash is 1.0.0. The header it writes is git-ignored and only the boot screen includes it.
  - Settings → SYSTEM → `ABOUT`: the name, the version, and a short text written in-world (as if the device were a
    Sibyl System terminal), the device line still saying what it really is (a training log).
  - The web app shows the same name and the server's version in MORE / the side menu's foot.

## Web app in React (owner, 2026-12-24)

- "the dashboard should be built in react later read also /new-component-framework": the web app is React +
  TypeScript, built as a design system with the `new-component-framework` skill. Details: design spec, "Web app
  framework".

## The web app is a full stand-in (owner, 2026-12-24)

- "i should be able to use the web app to also do the same things I do on the esp32, in case I'm doing workout
  outside my network since i can still use tailscale, but I don't have access to the esp32". REQUIREMENTS Y11: the
  web app logs sessions too (phone first), and its sets sync to the device like any record.


## Exercise pictures style (owner, 2026-12-24)

Owner picked the **wireframe** style (grid, corner brackets, cyan wireframe with a tapered torso, hexagon head and
diamond joints, dashed start pose, the weight as a white target). Not the plain style, not the segmented one.

## Working mode (owner, 2026-12-24)

- "STOP ASKING UNNECESSARY QUESTIONS, GO UNATTENDED JUST PSH": when a plan is done and reviewed, merge it into
  `main` and push to `origin` (github.com/civilblur/esp32-workout) without asking. Don't ask questions a sensible
  default answers; decide, log the ruling, keep going.
- "you can bypass the queue since your flash is very lighweight": small flash/monitor runs on
  `/dev/cu.usbserial-16` may run `firmware/tools/device.sh` directly; heavy runs still go through the test queue.
- 2026-12-24 evening: "continue unattended, you may run 3 workers, and bypass the queue when needing to build and
  flash": up to 3 agents at once; device builds and flashes on `/dev/cu.usbserial-16` run directly, not via the queue.
- The board must look like the mockups: the owner judges progress on the board itself.

## Home Assistant and the server (owner, 2026-12-25)

Relayed from the esp32-music-display session, then answered in this repo's plan 6 question:

- "then go with recommended, and note that if the server is down you should still be able to use the device":
  Home Assistant runs direct on the device (not through the workout server); the server is for workout data,
  real-time sync and time; the device stays fully usable with the server down, only sync waits (REQUIREMENTS A13,
  Y12, Y13). This replaced the server-hosted connection approved earlier the same day ("do that then").
- "How should the web app reach Home Assistant?" → "Server's own login (Recommended)": a second, server-side login
  for the web app only (media controls, trigger buttons, entity pickers); the device never depends on it (A14).
- The owner asked whether the rest timer and the logs can sync in real time: planned as plan 6d (Y14).
- Design: `docs/superpowers/specs/2026-12-25-home-assistant-design.md`; plan: `docs/superpowers/plans/2026-12-25-home-assistant.md`.
- 2026-12-26: "note that we have other works too, so be aware of not running too heavy loads at the same time": the
  machine is shared with other projects. Heavy runs (full suites, e2e, sim shots, device and Docker builds) go through
  the shared test queue one at a time, never side by side; check the load first (`uptime`; hold over ~20 on its 10
  cores). A load watch (caw-load-watch, over 24 / under 12) reports to the orchestrator.
- 2026-12-26: the owner logged in to Home Assistant on the board. Presence (their words): "I want to also include the
  presence sensor ability to sleep the screen using it, the nerv os project has the function built in already, so it
  has priority over the other, since if no one is at the location anyway, no need to keep the screen on. If home
  assistant drop out, fallback to the other options and don't just assume the sensor says i'm not present". A real
  "no one there" turns the screen off and wins over the keep-on rules; Home Assistant gone or the sensor unknown →
  presence unknown, never absent: the other screen rules apply (plan 6b).
- 2026-12-26: "note that trigger and many home assistant integration has code ready from nerv os": for triggers,
  media, notifications and the rest of the Home Assistant work (plans 6c, 6e), copy esp32-music-display's code first
  (`components/trigger`, `components/media_source`, `components/home_assistant`, read only) and fit it; write new code
  only where NERV OS has nothing. Each copied file keeps the "Copied from esp32-music-display" first line.
- 2026-12-27: "consider that there are other agents, so don't run heavy tests all at once": anything beyond a single
  test file (any e2e spec, a host-suite filter, sim shots, device and Docker builds, a whole-server cargo test) goes
  through the test queue, never beside another run; with the 5-minute load over 20 even single files wait.

## Dumbbell motion (owner, 2026-12-26)

- "Add animation to when adjusting the dumbbell weight." The dumbbell view's plates slide on and off as the
  load changes, on the board and later on the web (DESIGN-LANGUAGE "Motion", mockup `docs/mockups/dumbbell-motion.html`).
- 2026-12-27, the web media bar: "For the web mobile version, similar to the mobile, you can change the bottom tab
  area to the music player control while in a workout, and have the back button take you back home … for the tablet
  version, you can keep the music player above the tab menus instead to show both of them at once. And for desktop,
  you can show the music player always at the bottom. On mobile while in workout, reduce the backbutton to a chevron
  only while keeping it tap friendly". Built in plan 6e-7 (the plan's task carries the details).
- 2026-12-27: "the alarms could be sent over to home assistant righty to broadcast it?" and "nerv does not have it":
  the board sends the rest alarm to Home Assistant when a rest ends (new code, nothing to copy from NERV OS).
  Settings → HOME ASSISTANT → Rest alarm: Off (default), Notify (phone push) or Speaker (announce on a media player).
  Plan 6c, task 6c-6b.
- 2026-12-27: "I want all future worktrees on orca": every new worktree is made with `orca worktree create --name
  <name> --no-parent --branch <branch> --setup skip --json` (the orca-cli skill), never `git worktree add`; it is
  removed with `orca worktree rm` once its branch is merged. The test queue's own temporary job worktrees are the
  queue's and go when the job ends.
- 2026-12-27: "let it auto stop the alarm after 10s": every rest alarm (the board's, the web's and the Home Assistant
  speaker announcement) stops on its own 10 s after it starts; a tap stops it sooner. "and expose this as an option":
  a setting (settings record `rest_alarm_stop_s`: 5, 10 default, 30, or 0 = until tapped) on the board and the web.
- 2026-12-27: "Can i place the login in an env for now?" and "my login is local only anyway so no worries, so i use
  login details as normal. Create the file for me and i'll fill it out": `server/.env` (git-ignored, 0600) holds
  `WORKOUTD_HA_URL`, `WORKOUTD_HA_USERNAME`, `WORKOUTD_HA_PASSWORD` for the server (web) side; plan 6e reads it. The
  board keeps its own login. Never commit the file; agents never print it.
- 2026-12-28: "Alarms are ephemeral, and are intend to only remind the user during the workout session ... it isn't
  used as the traditional wakeup alarm, but for a quick reminder to get back to do the next set." A rest alarm is a
  short in-session nudge, never a long-running alarm. "The presence sensor still is prioritized so that if I'm not
  present it should still remain sleeping as no one is there": presence wins over a rest alarm's screen wake (an empty
  room stays dark).
- 2026-12-28: on the sleep schedule: "it should be possible to set any range, eg 20:00 to 06:00" (the schedule takes
  any OFF FROM / TO range, crossing midnight).
- 2026-12-28: "There should never be an alarm that remind me to workout, they are only alarms between my sets": no
  alarm (sound, ringing) ever reminds the owner to train. Alarms exist only for the rest between sets. The T2 reminder
  ("you haven't worked out in X days") stays a silent banner on the home screen plus a Home Assistant notification.
- 2026-12-28: the workout reminder (T2, and its heads-up T3): "You can show it on the monitor to take over the screen at
  large, so that it requires a manual tap to dismiss it, no need for home assistant sound, so this reminder can show
  from the sleep schedule yes". The reminder is a full-screen takeover on the board that stays until tapped; no Home
  Assistant notification for it; it shows when the display's sleep window ends (never during sleep hours; presence
  still wins, an empty room stays dark). The sleep schedule stays a display setting.
- 2026-12-28: "the never should not be an option": ALARM STOPS AFTER offers 5, 10 (default) and 30 s only, on the
  board and the web. A stored 0 (the old "Never") reads as 10, like any other unknown value.
- 2026-12-28: "jrn is more important so don't restart without their permission, there are time they cannot answer either when eg their session runs out." Colima/Docker is shared with the jrn repo sessions: never restart Colima or touch shared Docker without a fresh ok from the jrn sessions (jrn dev and jrn subdev) at that moment; no answer means no restart, and never block their queue jobs waiting for one.
- 2026-12-28: "why is voice the thing to choose when it's supposed to be a sound like the rest alarm": the Home
  Assistant rest alarm's Speaker plays the rest alarm sound (the one picked in Settings: Chime, Pulse, Bell, Triple
  beep) on the media player, not a spoken message; no Voice picker.
- 2026-12-28: "why shouldn't i be able to switch account?" (about the web's Home Assistant login when the server's
  WORKOUTD_HA_* settings are set): the web can log in to Home Assistant as another account even with the env login
  set; a web login wins, LOG OUT goes back to the env login, and the page says which one is in use.
- 2026-12-28: "rotation of screen should be supported too, see how nerv os implemented it": Settings → SCREEN →
  Screen rotation (0°, 90°, 180°, 270°; touch follows), from esp32-music-display's SCREEN ROTATION
  (`docs/features/display.md` "Screen rotation", REQUIREMENTS A15).
- 2026-12-28: "I just want the audio triple beep or the other sounds i've chosen to play, not a tts": no
  text-to-speech anywhere in the rest alarm (no `tts.*` entity, no Piper, no spoken message). The Speaker plays only
  the chosen rest alarm sound file. With the web's REST ALARM Off it plays nothing and says No sound.
- 2026-12-28: "add ability to test the beep via home assistant, currently it only plays on the device": SEND TEST
  plays the sound on the Home Assistant media player, on the board (Rest alarm on Home Assistant page) and on the web
  (Settings → HOME ASSISTANT, through the server's own login).
- 2026-12-29: "The media player handling needs the different layers that nerv os offers, like the selection of the
  player entity in home assistant, then a different entity for the actual control (play pause next prev) and then one
  for the audio level (volume) these are three different entities in home assistant when you have a more complex audio
  setup": Home Assistant settings get three media entities (the media player shown, the one controlled, the one whose
  volume changes), each defaulting to the media player, as in esp32-music-display's MEDIA PLAYER → VOLUME section.
- 2026-12-29: "idk if you need a specific one for the speaker one too, because the media player isn't the same as the
  speaker": the Speaker rest alarm and its SEND TEST play on an Alarm speaker of their own (Rest alarm on Home
  Assistant page, the web's ALARM SPEAKER beside SPEAKER), defaulting to the media player.
- 2026-12-29: "One home is fine and I'd like to add MCP"; "Make it read write". The server stays sized for one
  home (single SQLite connection is fine). Add an MCP endpoint on the server, read and write, reached with its own
  named, revocable token made in the web's Settings (not the web password, not the board's token; the assistant does
  not pair). Writes go through the same rules as the web's edits (conflicts, never lose a set).
- 2026-12-29: Owners are architecture, not docs: "it has to go through a owner before being able to send changes and
  write them ... so that if there are any race conditions or any invalid characters it will have that layer to be
  able to stop it". The server is split into feature slices; each slice owns its data and is the only writer, through
  one entry point that checks input and serialises changes; other code cannot reach its tables (a check enforces it).
  Order: slices with owners first, then the read-write MCP endpoint on top of them. "put an expert on this to review
  the architecture and how to build it, expert review that plan before starting".
- 2026-12-29: "I want to have a database daily backup as well that should keep seven copies only if anything has
  actually changed the oldest one first". The daily backup is skipped when nothing changed since the newest backup,
  so seven copies are seven different states; the oldest is removed first.
- 2026-12-29: "Allow to also stop the send test while it is still running" (SEND TEST on the speaker, board and web).
- 2026-12-29: "allow to select multiple speakers as multi-select checkbox in the dropdown to select multiple alarm
  speakers": the rest alarm on Home Assistant plays on every chosen alarm speaker (board and web).
- 2026-12-29: "I want the music bar on the web version to display when you're inside a routine like how you already
  show it even before a logged set on the board version": the web session page shows the media bar as soon as a
  routine is open, before the first logged set, as the board does.
- 2026-12-29: "The adjustment for placing "kg" in "weight (kg)" label should also reach the board": the board's weight
  label reads "Weight (kg)" like the web's WEIGHT (KG).
- 2026-12-29: STOP TEST stopping whatever plays on the chosen speakers stays; "keep the test short only then like 3s or
  so, so that I don't feel the need to actually stop it": SEND TEST plays about 3 s.
- 2026-12-29: "the options for the notify, and the speakers, and the light is now quite mixed up, structure this
  better." The reference light is called "Relative brightness"; on the web it dims with an artificial black overlay
  (no screen brightness API there). Use NERV OS's brightness scale (read its code).
- 2026-12-29: "The board also needs a better structure of its settings, using drill downs instead of having everything
  flat. specifically for the display settings, you can reference what nerv os has already done." Other NERV settings
  hierarchy is less relevant: this app serves a different purpose.
- 2026-12-29: NERV OS's "level": the entity that is displayed as the volume level is separate from the Volume control
  entity that changes it. Replace the volume slider with tap buttons to step the volume up and down, as NERV OS does.
- 2026-12-29: "the music metadata needs to support displaying CJK too, right now it just shows rectangular blocks".
- 2026-12-29: "The triggers you add to the music page should also display as icon in the workout bottom row music
  control, like how the workout trigger shows there today for both the bar and the music page."
- 2026-12-30: Correction to the volume buttons: "keep the volume slider interaction as is so that you can still slide,
  but do note that i still want the separation of what the slider shows in volume level and what is actually being set
  as the volume". The slider shows the Volume level entity's value; sliding sets the Volume control entity. Whether
  that changes the level is not the app's concern: the level can come from another device (as NERV OS does).
- 2026-12-30: The goal is production. Before it, walk the web app by hand in Orca's browser, check that the board and
  the web stay in sync, write down every finding, then fix them.
- 2026-12-30: Backups may stay on the same disk as the database: the owner copies that content to a remote place
  already. A local backup tool is enough.
- 2026-12-30: Prove a restore from start to finish on a populated instance: make many changes, restore, and check that
  everything is still there.
- 2026-12-30: The web app needs no install as a PWA (plain HTTP on the local network, no HTTPS for now). It should run
  offline for most things and sync again once the connection is back.
- 2026-12-30: Board pushes keep skipping the content checks (never refused), as recommended.
- 2026-12-30: "you can't assume HTTPS every time … most of the time it will not be that". Plain HTTP on the local
  network is the normal case: every web feature must work, or have a fallback, without a secure context (no service
  worker, no Wake Lock). HTTPS is an extra, never a requirement.
- 2026-12-30: "The web app doesn't need a screen on time as a web app so it is not expected for a web app to keep it
  screen on." No screen-on workaround in the web app (no hidden video, no hint to raise the timeout); Wake Lock on a
  secure context may stay as it was.
- 2026-12-30: The web and the board must not compete over state; they stay in sync. Example: logging a set starts the
  rest timer, and the timer should be the same on both devices (and on every open web session). Where they could
  compete, the server is the single source of truth, because several web sessions may be open and syncing through
  the server is quickest.
- 2026-12-31: Source of truth, clarified: "if I'm on multiple devices and have the web page open and do activity, the
  server need to figure out how to merge the activity and asap push out the current state to the devices so they're in
  sync … if the timer I start on the board is running, my other ipad for example should be able to get the same timer
  started on their side, and if two started the same time, conflict has to be sorted out by the server and pushed out
  to the devices as the arbitrator of truth." The server actively merges, decides conflicts and pushes the resulting
  live state at once; devices show the server's state. (The board still works offline per Y12 and takes the server's
  state when it is back.) Other devices follow what was done on one.
