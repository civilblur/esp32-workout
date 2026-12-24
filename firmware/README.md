# firmware

The ESP-IDF project (`sibyl_os`) for the Guition ESP32-4848S040 (ESP32-S3). The firmware base builds, passes the host tests and runs in the simulator; it boots on the board with the five-tab frame and the Wi-Fi setup. Build, flash and test commands: `../docs/DEVELOPMENT.md`.

| Folder | What |
| --- | --- |
| `components/<slice>/` | Feature slices (`include/<slice>/`, `src/{model,port,service,adapter,ui}/`), one README each |
| `main/` | Builds the services and wires them; no feature rules |
| `sim/` | The Mac simulator (LVGL on SDL) for screens and screenshots |
| `tests/host/<slice>/` | Host tests (doctest, sanitizers); fakes in `tests/host/fakes/` |
| `tools/` | Build, flash, simulator and check scripts (from esp32-commute-simple) |
| `assets/` | Fonts and images |

Design: `../docs/superpowers/specs/2026-12-24-workout-app-design.md`.
