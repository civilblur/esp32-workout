# Foundations

Lessons for building firmware for an ESP32-S3 touchscreen, learned on this project and written so they hold for
the next one. Each file covers one topic; each rule says what to do, why, and which mistake it prevents.

## Topics

| File | What it covers |
| --- | --- |
| [hardware-bringup.md](hardware-bringup.md) | Getting a new board running: pins, display, touch, sensors, writing facts down once |
| [toolchain.md](toolchain.md) | ESP-IDF, the device compiler against the host compiler, warnings, pinned dependencies |
| [flash-and-crashes.md](flash-and-crashes.md) | Partition layout, app headroom, updates, core dumps, boot checks |
| [memory.md](memory.md) | Internal RAM against PSRAM, budgets, capped and checked allocations, measuring |
| [storage.md](storage.md) | NVS, files, the micro SD card, caches, settings, backups |
| [architecture.md](architecture.md) | Feature slices, layers, the purity rule, threading, errors |
| [integrations.md](integrations.md) | Features and providers, ports and their schemas before providers, declarative mappings, a fake provider from day one, events and conditions |
| [rendering.md](rendering.md) | LVGL on an RGB panel: buffers, frame-locked redraws, partial updates, animation |
| [fonts-and-media.md](fonts-and-media.md) | Fonts and glyph coverage, CJK, icons, decoding images |
| [colour.md](colour.md) | Colours taken from artwork, contrast that keeps the art visible, fades |
| [ui-kit-and-input.md](ui-kit-and-input.md) | A shared UI kit, screens, touch and gestures, UI copy from a spec |
| [backlight-and-power.md](backlight-and-power.md) | Backlight PWM without audible noise, brightness, dimming, schedules |
| [time.md](time.md) | Time sync, time zones, schedules across midnight |
| [connectivity.md](connectivity.md) | Wi-Fi, Home Assistant, other HTTP services, Bluetooth, retries |
| [security.md](security.md) | Secrets, eFuses, locks, what to log, outside data that must not break the parsers |
| [testing.md](testing.md) | Host tests with sanitizers, fuzzing, a simulator, smoke checks, device checks, memory benchmarks |
| [serial-and-debugging.md](serial-and-debugging.md) | Serial commands, driving the board from scripts, a device queue, logs that summarize themselves |
| [working-with-agents.md](working-with-agents.md) | Running AI coding agents on firmware: instructions, resume points, decisions, checks |

## How a file is written

Each file starts with one paragraph on its scope, then its rules. A rule has a short heading, the rule in plain
sentences, and two lines:

- **Why:** the reason.
- **Mistake it prevents:** what went wrong without it.
