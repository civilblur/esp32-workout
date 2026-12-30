# Handoff from the sibling projects (2026-12-24)

Both sibling projects run on the same board model (Guition ESP32-4848S040). Read only: copy from them, never write,
build, flash or run anything there.

| Project | Path | What to take |
| --- | --- | --- |
| esp32-music-display ("NERV OS") | `/Users/caw/git/esp32-music-display` | Home Assistant (`components/home_assistant`, `docs/features/home_assistant.md`), auto sleep / auto dim / presence (`components/screen_schedule`, `docs/features/screen_schedule.md`), media player control (`components/player`, `components/trigger`) |
| esp32-commute-simple | `/Users/caw/git/esp32-commute-simple` | Repo structure, board bring-up, `shared`, `ui_kit`, `network`, `local_time`, `logbook`, `copy`, `settings`, `setup`, the simulator, host tests, `tools/` (`device.sh`, `sim.sh`, `test-host.sh`), partition table |

## Copied so far

| Path | From |
| --- | --- |
| `docs/foundations/` | esp32-commute-simple (project-only parts already stripped there). esp32-music-display has a newer set with project-only blocks; compare when a rule seems missing. |
| `docs/HARDWARE.md`, `docs/references/` | esp32-commute-simple |
| `firmware/components/{shared,ui_kit,copy,calendar,local_time,logbook,network,board,setup}`, `firmware/tools/`, `firmware/sim/`, `firmware/tests/host/`, partition table | esp32-commute-simple (adapted: `WORKOUT_` Kconfig prefix, SIBYL look, commute parts removed; `calendar` is the `Date` helpers only) |
| `firmware/tools/boot_version.py` and its use in `device.sh` | esp32-music-display (adapted to `SIBYL SYSTEM OS`) |
| `firmware/components/{app,app_shell}` | new, built on the commute `app` pattern (start plan, serial commands) |
| `firmware/tools/make_cjk_font.py`, `ui_kit/model/glyph_table.h`, `ui_kit/port/glyph_store.h`, `ui_kit/adapter/partition_glyph_store.h`, `ui_kit/src/ui/cjk_font.cpp`, `sim/sim_glyph_store.*`, `firmware/assets/fonts/Unifont-OFL.txt` | esp32-music-display's Unifont fallback (`tools/make_unifont.py`, `ui_kit/model/unifont_table.h`, `port/unifont_store.h`, `adapter/partition_unifont_store.cpp`, `ui/unifont.cpp`, `sim/adapter/file_unifont_store.cpp`), 2026-12-29 (adapted: CJK only, 23 934 glyphs in 97 blocks; a masked block index, as the chosen Han are scattered; the title's 24 px snapped (each Unifont pixel 2 × 2 px), a box filter only off the multiples of 8; a table id checked at start; a dotted U+FFFD for a missing character and nothing for an emoji; only the media metadata's labels have it) |
| `firmware/components/display/` (models, `ScreenService`), `shared/model/setting.h`, `board/model/backlight_curve.h`, `set_backlight_level` (11-bit LEDC) | esp32-music-display at 63816ace: `screen_schedule`'s backlight half, its tests and its wake overlay rule (adapted: namespace `display`, NVS `display`, no Home Assistant yet, kept on for the session; pages are ours) |

## What to skip

- SL, Trafiklab, weather, calendar, favourites, commute (esp32-commute-simple); Plex, CalDAV/TODO, alert, pattern lock,
  device stats (esp32-music-display), unless the owner asks for them.
- The NERV look: this project uses `docs/DESIGN-LANGUAGE.md`.

- To copy (owner, 2026-12-24): esp32-music-display `tools/boot_version.py` and its use in `tools/device.sh` (boot version bump per flash), adapted to SIBYL SYSTEM OS; its boot heading and ABOUT screen as the pattern.
