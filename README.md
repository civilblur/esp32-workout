# esp32-workout

A touchscreen at home for planning and logging strength training: define exercises and routines, log sessions, get
the next routine suggested from what you trained, and a nudge when it's been too long. A small server on the home
network keeps the history and draws graphs. Doubles as a calm Home Assistant panel (music controls, a screen that
follows the room's light).

- `firmware/`: ESP32-S3 (Guition ESP32-4848S040), ESP-IDF, LVGL
- `server/`: sync server + graphs page, one Docker container
- `protocol/`: the sync API contract shared by both
- `docs/`: start with `docs/REQUIREMENTS.md`

Status: design draft, no code yet.
