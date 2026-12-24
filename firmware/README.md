# firmware

The ESP-IDF project for the Guition ESP32-4848S040 (ESP32-S3). Not built yet.

| Folder | What |
| --- | --- |
| `components/<slice>/` | Feature slices (`include/<slice>/`, `src/{model,port,service,adapter,ui}/`), one README each |
| `main/` | Builds the services and wires them; no feature rules |
| `sim/` | The Mac simulator (LVGL on SDL) for screens and screenshots |
| `tests/host/<slice>/` | Host tests (doctest, sanitizers); fakes in `tests/host/fakes/` |
| `tools/` | Build, flash, simulator and check scripts (to copy from esp32-commute-simple) |
| `assets/` | Fonts and images |

Design: `../docs/superpowers/specs/2026-12-24-workout-app-design.md`.
