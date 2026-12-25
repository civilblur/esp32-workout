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
- 2026-12-25, Home Assistant (relayed from the esp32-music-display session; replaces the server-hosted idea approved
  here earlier the same day): "then go with recommended, and note that if the server is down you should still be able
  to use the device". (1) Home Assistant runs direct on the device (media player, presence, auto sleep/dim, light
  follow, trigger buttons), reusing esp32-music-display's code. (2) The server is for workout data, real-time sync and
  time (its time in every reply; SNTP fallback). (3) The device stays fully usable with the server down: logging, the
  rest timer, routines, history and every Home Assistant feature keep working; only sync waits; nothing on the device
  blocks on the server. Advice: ~/git/.test-queue/handoff/esp32-workout-ha-advice.md. Also (owner, here): Home
  Assistant should be available in the web app too (how: see plan 6).
- 2026-12-25 (owner, here): the web app reaches Home Assistant through the server's own, separate Home Assistant
  connection (a second login, server-side, for the web app only); the device never depends on it.
