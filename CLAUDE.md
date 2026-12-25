# Workout display

Monorepo: ESP32-S3 touchscreen firmware (`firmware/`, Guition ESP32-4848S040) for planning and logging strength
training, plus a small sync server (`server/`, one Docker container) that stores the history, draws graphs and serves
the web app (`server/web/`, React). Status: firmware, server and web app built; see `docs/RESUME.md`.

Resume point (current state, next step): `docs/RESUME.md`.

Read first: `docs/REQUIREMENTS.md`, `docs/GLOSSARY.md`, `docs/superpowers/specs/2026-12-24-workout-app-design.md`,
`docs/DESIGN-LANGUAGE.md`, `docs/foundations/README.md`, `docs/HARDWARE.md`. Where everything lives:
`ARCHITECTURE.md`. What was taken from the sibling projects: `docs/HANDOFF.md`. For web work, read
`server/web/docs/README.md` first.

## Rules

- **Browsers:** never the chrome-devtools MCP (or claude-in-chrome), and never `open <url>` into the owner's Chrome or
  Safari. Allowed: Orca's built-in browser through the `orca` CLI, and Playwright (headless or its own window),
  subagents included. (Owner, 2026-12-24; clarified 2026-12-25.)

- `/Users/caw/git/esp32-music-display` ("NERV OS") and `/Users/caw/git/esp32-commute-simple` are read only: copy
  from them, never write, build, flash or run anything there.
- New terms go into `docs/GLOSSARY.md` first. The owner says "workout" for an exercise; code and docs say
  `exercise` (GLOSSARY).
- Every word on a screen comes from the copy table (`firmware/components/copy`).
- Never lose a logged set: nothing deletes journal records the server hasn't confirmed (REQUIREMENTS P1, Y3).
- Owner notes (things the owner said that every agent should know): `docs/OWNER-NOTES.md`.
- The owner types the Wi-Fi password, Home Assistant login and server token on the device. Never commit secrets.
- No eFuses: never burn one, and no config that burns one (see esp32-music-display's CLAUDE.md for the list).

## Device

- This project's board: **`ESPPORT=/dev/cu.usbserial-16`** (owner confirmed 2026-12-24, after a reset on that
  port). Only this port may be flashed, monitored, reset or erased. macOS may renumber a port after a replug: if `-16`
  is gone, ask the owner instead of guessing.
- Other boards, never touch: `/dev/cu.usbserial-110` (esp32-commute-simple's board per its CLAUDE.md),
  `/dev/cu.usbmodem1323201` (the XIAO, confirmed by unplugging 2026-12-24).
- **The XIAO board belongs to session mona2: never write to it** (no flash, erase, monitor, reset). Owner, 2026-12-24.
