# Architecture

Where things live in this repo. `CLAUDE.md` points here; when a doc, folder or component is added, list it here.
The general rules the firmware follows (feature slices, layers, purity, one main loop) are in
[docs/foundations/architecture.md](docs/foundations/architecture.md).

## Top level

| Folder | What |
| --- | --- |
| `firmware/` | The ESP-IDF project for the device (`firmware/README.md`) |
| `server/` | The sync server and graphs page, one Docker container (`server/README.md`) |
| `protocol/` | The sync API contract and JSON fixtures shared by both sides (`protocol/README.md`) |
| `docs/` | Everything below |

## Docs

| Doc | What it holds |
| --- | --- |
| `docs/REQUIREMENTS.md` | What the product must do, numbered, with the owner's source for each row; open questions Q1–Q10 |
| `docs/GLOSSARY.md` | Every term; new terms go here first |
| `docs/DESIGN-LANGUAGE.md` | The Psycho-Pass-inspired look: colours for dark and light mode, shapes, type, motion, home sketch |
| `docs/superpowers/specs/2026-12-24-workout-app-design.md` | The design: sync, server, firmware slices, light follow, suggestion, reminder |
| `docs/superpowers/plans/` | Task plans that build the specs: `2026-12-24-firmware-base.md` (plan 1 of 6, with its copy map) |
| `docs/features/` | One doc per feature once built |
| `docs/OWNER-ROUTINE.md` | The owner's own training notes: muscle group pairs, Routine A/B with variants, the weekly schedule |
| `docs/OWNER-NOTES.md` | What the owner said that every agent should know |
| `docs/HANDOFF.md` | What was taken from esp32-music-display and esp32-commute-simple |
| `docs/HARDWARE.md` | Board facts (copied from esp32-commute-simple) |
| `docs/references/` | Datasheets: ESP32-S3, ST7701S, the board's specification, pins and dimensions |
| `docs/foundations/` | The general rules for any ESP32-S3 touchscreen project (copied) |

## Firmware components

Each `firmware/components/<slice>/README.md` says what the slice is; the table with sources is in the design spec,
"Firmware slices".
