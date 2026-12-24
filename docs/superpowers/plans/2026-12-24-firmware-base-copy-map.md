# Firmware base: what to copy from esp32-commute-simple (research, 2026-12-24)

Read-only research for `2026-12-24-firmware-base.md`. S = `/Users/caw/git/esp32-commute-simple` (ESP-IDF project at
its root), M = `/Users/caw/git/esp32-music-display`, W = this repo (ESP-IDF project in `firmware/`). Line numbers are
S's at commit `079f47a8`. Read only: copy files out, never write, build or run anything in S or M.

## Components

| Part | Holds | Base takes |
|---|---|---|
| board | panel, touch, backlight, LVGL + C++ memory, crash count, serial reader | whole (cuts below) |
| shared | main loop, NVS store, clock, HTTP client, json, backoff, store guard | whole |
| ui_kit | widgets (tab_bar, keyboard, password_field, page, nav_bar…), roles, fonts | whole; optional drop: glance, line_chip, line_badge, notice_line, art, weather_icons |
| copy | trilingual copy table, time_text | whole; prune to the ids the kept UI uses; add the workout ids |
| network | EspWifiRadio, NetworkService, NetworkStore, device name | whole; `network/include/network/model/device_name.h:11` prefix `"SL-Display-"` → `"SIBYL-"` |
| local_time | SNTP, ClockService, stockholm_time | whole; needs `calendar/date.{h,cpp}` only |
| logbook | log ring, event log, crash tail, LoggedKvStore | whole; rename `note_sl_failure` (`port/event_log.h:19`, `logbook.cpp:253,282`, `log_record.h:34`) → `note_fetch_failure` |
| app_shell | frame (status bar, content, tab bar), weather_row | `frame.h/.cpp` only, 5 tabs; drop weather row, EventArt, event band |
| setup | first-run screens | `wifi_list`, `wifi_password`, `wifi_unusable`, `clock_waiting`, `language`, `setup_parts`; split `setup_views.h` at :86-170; drop `get_target_value`, `get_weekday_copy` |
| settings, display | — | not in the base (commute/calendar coupled) |
| demo | demo radio, clock, memory KV store, transit | all but `demo_transit_source.*` |
| app | 14.5k lines, all commute | new thin app; salvage pure `model/start_plan.*`, `model/page_stack.*`, `model/serial_command.*` (trim commute commands), `src/ui/find_label.cpp`, `safe_start.cpp`, `start_up.cpp` (+views), `wifi_wait.cpp` |

## Couplings to cut

| Where | Uses | Cut |
|---|---|---|
| `board/CMakeLists.txt:17` REQUIRES app; `board/include/board/serial_reader.h:9` | `app::SerialCommand`, `parse_serial_command`, `kSerialLineMaxBytes` | keep `serial_command` and `start_plan` in the new app (pure; no cycle) |
| `board/src/adapter/crash_count.cpp:7` | `app::next_crash_count`, `get_crash_start_mode`, `kCrashWaitMs`, `kCrashCountClearMs` | same |
| `local_time/CMakeLists.txt:10` REQUIRES calendar | `calendar::Date` + day helpers | copy `calendar/date.{h,cpp}` as a tiny `calendar` slice |
| `board/src/adapter/cxx_memory.cpp:36`, `serial_reader.h:13`, `main/Kconfig.projbuild` | `CONFIG_COMMUTE_*` | rename to `CONFIG_WORKOUT_*` |
| `app_shell/include/app_shell/frame.h:24`, `frame.cpp:164-177` | `AppTab {commute, favourites, settings}`, tab copy and glyphs | `AppTab {home, routines, stats, music, settings}` |
| `setup/CMakeLists.txt:10` REQUIRES commute, transit | `setup_views.h:16-22`, `setup_parts.h:8,52` | copy only the Wi-Fi/language/clock files |
| `demo/CMakeLists.txt:9` | `demo_transit_source.*` | drop the pair |
| `tools/check_purity.py:13` | `FEATURE_SLICES` | the workout slices |

Wi-Fi setup logic: `network::NetworkService` holds the state; S's `app/model/setup_flow` and
`app/src/ui/setup_controller.cpp` are commute-bound: write a short Wi-Fi-only flow (language → wifi_list →
wifi_password | wifi_unusable → clock_waiting → done). Keyboard: `ui_kit/src/ui/keyboard.cpp`, model
`ui_kit/src/model/keyboard_keys.*`, API `ui_kit/include/ui_kit/widgets.h:357-430`.

Tab bar: `ui_kit::make_tab_bar(parent, span<TabItem>, selected)` (`tab_bar.cpp:39`); `TabItem`, `TabGlyph` at
`widgets.h:146-158`, glyph → icon at `tab_bar.cpp:22-34`. Frame: `app_shell::make_frame(FrameView)` (`frame.h:55`). No
screen registry: S's `AppController::show_tab` (`app_controller.cpp:443-460`) switches on the tab.

## main/app_main.cpp (S :456-510)

Order: `read_crash_start` → `logbook::start_logbook` → reset log → `wait_after_crashes_before_display` →
`shared::start_nvs` → `start_json_memory` → `board::start_board` → `note_display_started` → `log_memory`,
`log_saved_networks` → `new Device` → touch callback → `loop.start` → on the loop: `start_serial_dispatch`,
`app::start_app`, delete the boot screen → `start_serial_reader` → memory and health jobs. Commute-only: includes
:31,38,40,50,52-68; :87-106; Device members :199-257, stores :264-279; `make_app_ports` :286-317 parts;
`log_saved_stops` :337-360 (+:473); health :398-399; test helpers :413-447; dispatch :484,490-495; log :502,505.
`main/CMakeLists.txt`: REQUIRES :9, Trafiklab key :12-23, SL fixture :27-29. Root `CMakeLists.txt:45`
`project(commute_display)` → `project(sibyl_os)`; keep the cJSON limit :57-61 and the git version block.

## tools/

Take: `device.sh`, `serial_port.sh`, `shared_build_dir.sh`, `device_lock.py`, `serial_log.py`, `log_dump.py`,
`summarize_log.py`, `sim.sh`, `test-host.sh`, `fetch_deps.sh`, `pinned_deps.cmake`, `deps.txt`, `check_purity.py`,
`make_fonts.sh`, `font_deps.txt`, `fix_font_cmaps.py`, `tabular_digits.py`, `copy_chars.py`, `icon_chars.py`,
`check_glyphs.py`, `check_roles.py`, `check_layout.py`, `queue-device.sh`; from M `boot_version.py`.
Skip: trafiklab_key, make_web_page, make_web_copy, web-preview, capture_sl, board_day*, weather icons, lunar*,
overnight_check, make_dist.

Changes: `device.sh:26,32` `COMMUTE_ESP_DIR` → `WORKOUT_ESP_DIR`, default `firmware/build/esp` (own ESP-IDF 5.5.1
install, done 2026-12-24); `:20,79` `COMMUTE_TEST_BUILD` → `WORKOUT_TEST_BUILD`; `:89-90,125` binary names follow
`project()`; drop `dist` `:110-121`. `shared_build_dir.sh:4-7` puts output in the git root's `build/` → must be
`firmware/build/` (W ignores only that). `queue-device.sh:14,36,38,47`: queue path, label, command
`firmware/tools/device.sh` (jobs run at the worktree root). `summarize_log.py:61`, `device_run.py` commute keys.
`test-host.sh:14,26` drop web page check and board_day test. `sim.sh:27,56,73,91-97` names and contact sheets.
Port: `serial_port.sh:5-25` → require exactly `/dev/cu.usbserial-16`, fail otherwise (also when ESPPORT differs);
every port action goes through it.

## Config

`sdkconfig.defaults`: keep :5-71, :73-79 (TLS), :84-105; drop :80-82 (httpd header), :106-107 (QR). `sdkconfig.test`:
`CONFIG_COMMUTE_TEST_COMMANDS` → `CONFIG_WORKOUT_TEST_COMMANDS`. `partitions.csv`: S's table with `art` cut to make
room for `journal` (spec: art 0.75 MB, journal 4 MB LittleFS, `log` keeps `0xf00000`). `main/idf_component.yml`,
`components/board/idf_component.yml`, `dependencies.lock`: all (idf 5.5.1, lvgl 9.2.2, st7701 2.0.3, gt911 1.2.1,
esp_lvgl_port 2.9.0). `Kconfig.projbuild`: keep test commands and the C++ malloc rule, renamed; drop demo data.

## sim/ and tests/host

Both glob `${repo_root}/components/*/src/{model,service,ui}` relative to their own folder: no path edits after the
move. Drop `tests/host/CMakeLists.txt:45-51` fixtures. Keep tests: shared, network, local_time, logbook, copy, ui_kit,
`smoke_test.cpp`, app `start_plan_test`, `page_stack_test`, `serial_command_test` (trimmed); all `fakes/`. Sim keep:
`sim_display`, `sim_main`, `sim_main_loop`, `sim_layout_check`, `sim_text_check`, `sim_tab_check`, `sim_finger`,
`sim_scenarios.cpp`, `sim_memory_kv_store.h`, `lv_conf.h`, `stb_library.c`, `sim_walk_steps.h`; scenarios `smoke`,
`ui_kit`, `start_up`, `app_states`; rewrite `setup`, `app`, `serial`. Drop `fake_sl.h`, `fake_calendar.h`, `sim_app.h`,
`sim_app_checks.cpp` and the commute scenarios.

## Fonts

Committed generated `.c` fonts in `ui_kit/src/ui/fonts/` (24). `make_fonts.sh` inputs: `font_deps.txt` (Inter 4.1,
Noto Sans HK, Material Symbols Rounded), `copy_chars.py`, `icon_chars.py` (`ui_kit/include/ui_kit/icons.h`); needs
`npx lv_font_conv@1.5.3` and fontTools. New tab glyphs (home, routines, stats, music) → add to `icons.h`, rerun.
`test-host.sh:15` runs `check_glyphs.py`.

## Boot version (M)

`M/tools/boot_version.py build|flash|commit <state.json>`: major when the `components/*` folder count changes, minor
when the `.cpp/.h` count under components/ and main/ changes, else patch; first flash 1.0.0. Writes
`components/ui_kit/src/ui/boot_version.inc` (`constexpr const char* kBootVersionText = "X.Y.Z";`, git-ignored). State:
`$shared_build_dir/device-out/version.json`. Calls in `M/tools/device.sh`: :77 build (before `idf.py build`), :86
flash (before flash), :88 commit (after). Shown: `M/components/ui_kit/src/ui/boot_screen.cpp:24-29` (`__has_include`,
else 0.0.0), heading :164 `"MAGI SYSTEM " + get_magi_version_text()`, `:257` returns `"V" + kBootVersionText`;
ABOUT `about_screen.h:11-23`, `about_screen.cpp:47`. S has no boot heading (start-up logo `app/src/ui/start_up.cpp`).

Docs to cite: S `docs/DEVELOPMENT.md` (commands :60-70, port and lock :72-74, toolchain :45-50, reconfigure :128-129,
build rules :318-325), S `CLAUDE.md:10-23`.
