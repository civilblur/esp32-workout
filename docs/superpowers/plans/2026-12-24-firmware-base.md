# Firmware base Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** SIBYL SYSTEM OS boots on the board (`/dev/cu.usbserial-16`) and in the Mac simulator: boot heading with the
version, first-run Wi-Fi setup, then an empty app frame with the five tabs HOME · ROUTINES · STATS · MUSIC · SETTINGS;
host tests and the simulator run from `firmware/tools/`.

**Architecture:** Copy the generic layers of esp32-commute-simple (board, shared, ui_kit, copy, network, local_time,
logbook, app_shell, the Wi-Fi part of setup, demo, sim, tests, tools) into `firmware/`, cut every commute coupling, and
write a new thin `app` (start plan, serial commands, boot screen, a Wi-Fi-only setup flow, the tab frame). No workout
features yet: they come in the next plans.

**Tech Stack:** ESP-IDF 5.5.1, C++23, LVGL 9.2.2, doctest host tests with sanitizers, SDL2 simulator, bash/python
tools.

**Spec:** `docs/superpowers/specs/2026-12-24-workout-app-design.md` ("Monorepo layout", "Firmware slices", partition
table), `docs/OWNER-NOTES.md` ("Internal name and version"), `docs/HANDOFF.md`. Copy map with S's file:line facts:
`docs/superpowers/plans/2026-12-24-firmware-base-copy-map.md` (read it first; S and M as defined there). Reviewed by
an Opus 5.6 reviewer 2026-12-24; its 25 findings are folded in below.

**Plan series** (one plan per part; each ends in working, testable software): 1 firmware base (this) → 2 server
core + protocol (Rust `workoutd`: records, sync push/pull, pairing, accounts, seed data, Docker) → 3 firmware domain
(journal, exercises, routines, session, history, suggestion, reminder, the device screens from the mockups) → 4
firmware sync + pairing → 5 web app (React design system + pages) → 6 Home Assistant slices (display, light follow,
media, triggers, sensors).

## Global Constraints

- S (`/Users/caw/git/esp32-commute-simple`) and M (`/Users/caw/git/esp32-music-display`) are read only: copy files out
  with `cp`/Read, never write, build or run anything there.
- Toolchain: this repo's own ESP-IDF 5.5.1 at `firmware/build/esp/` (installed 2026-12-24). Host-test archives
  (doctest 2.4.11, cJSON 1.7.18, lvgl 9.2.2, stb) are already in `firmware/build/deps/`, hash-checked against
  `tools/deps.txt`; fonts and `lv_font_conv@1.5.3` are already local (`firmware/build/fonts/`). Nothing in this plan
  needs the network except the ESP-IDF component manager (already proven to work).
- Pins: `idf >=5.5.1,<5.6.0`, `lvgl/lvgl ==9.2.2`, `espressif/esp_lcd_st7701 ==2.0.3`,
  `esp_lcd_panel_io_additions ==1.0.1~1`, `esp_lcd_touch_gt911 ==1.2.1`, `esp_lvgl_port ==2.9.0`.
- C++23; `shared::Result<T>`; pure `model/` (no ESP-IDF, no LVGL); one main loop (`docs/foundations/architecture.md`);
  `tools/check_purity.py` enforces it. Host tests compile only `components/*/src/{model,service}` (S
  `tests/host/CMakeLists.txt:30-35`): anything a host test calls lives in `model/` or `service/`.
- The only serial port ever used: `/dev/cu.usbserial-16`. Never `/dev/cu.usbserial-110` or `/dev/cu.usbmodem1323201`
  (the XIAO, session mona2's). Every port action goes through `read_serial_port` and, for exclusive runs (flash, logs,
  monitor), through the test queue (`firmware/tools/queue-device.sh`). No eFuse is burnt; nothing logs a network name
  or password.
- Every word on a screen comes from the copy table. The table keeps S's format `COPY(id, sv, zh_hk, en)` and the API
  `copy::get_copy(CopyId, Language)`; the app always passes `Language::en` (the UI is English); new rows carry the
  English text in all three columns *(my call; keeps `copy_chars.py`, `check_glyphs.py` and `make_fonts.sh` working)*.
- Names: project `sibyl_os`; Kconfig and env prefix `WORKOUT_`; Wi-Fi host name prefix `SIBYL-`; boot heading
  `SIBYL SYSTEM OS V<x.y.z>` (`V` capital).
- Never open a browser. Simulator screenshots are files, looked at with the Read tool.
- Commits: none unless the owner allows them (asked 2026-12-24: per-task commits on a branch `firmware-base`). Each
  task ends with its files staged and its message ready. **The device queue needs a commit** (S `queue-device.sh:25`
  `git rev-parse HEAD`), so Task 7 waits for the owner's answer.

## Review Focus

1. **Another serial port:** `ESPPORT=/dev/cu.usbserial-110`, or several `/dev/cu.usbserial-*` present → every port
   action refuses (or picks -16 only) with a message naming `/dev/cu.usbserial-16`. (Task 1 test.)
2. **Wrong Wi-Fi password or the network gone, or no answer:** the flow shows the "can't use this network" page and
   returns to the list; `joining` ends after `kJoinTimeoutMs = 20000` at the latest. (Task 5 test.)
3. **No internet, so no time sync:** joined Wi-Fi with the clock not synced → HOME at once; nothing waits for the
   clock. (Task 5 test.)
4. **Crash loop at boot:** three quick crashes → safe start, and a safe start opens no Wi-Fi. (Task 3 test.)
5. **No `boot_version.inc`** (simulator, host tests, first build): heading `SIBYL SYSTEM OS V0.0.0`, no build error.
   (Task 1 `boot_version_test.sh` "no state → 0.0.0"; Task 3 heading test.)

---

### Task 1: Project skeleton, config and tools

**Files:**
- Create: `firmware/CMakeLists.txt` = S root `CMakeLists.txt` whole (incl. :47-55 `lvgl_port_lib` define and
  `LV_ASSERT_HANDLER`, :57-61 cJSON limit), with `project(sibyl_os)` and the git "-dirty" check scoped to the firmware
  (`git status --porcelain --untracked-files=no -- .`)
- Create: `firmware/sdkconfig.defaults` (S :5-79, :84-105 and :106-107 `CONFIG_LV_USE_QRCODE`, which ui_kit's
  `qr_code.cpp` needs), `firmware/sdkconfig.test` (`CONFIG_WORKOUT_TEST_COMMANDS=y`), `firmware/partitions.csv`
  (below), `firmware/main/idf_component.yml` (S's + the board pins from S `components/board/idf_component.yml`, until
  Task 3 copies that file), `firmware/main/Kconfig.projbuild` (menu "SIBYL SYSTEM OS": `WORKOUT_TEST_COMMANDS`,
  `WORKOUT_CXX_MALLOC_RULE`), `firmware/main/CMakeLists.txt` + a placeholder `app_main.cpp` (empty `app_main`) until
  Task 6
- Create under `firmware/tools/` (copied from S, edited per the copy map §tools): `device.sh`, `serial_port.sh`,
  `shared_build_dir.sh`, `device_lock.py`, `device_run.py` (commute log keys removed), `serial_log.py`, `log_dump.py`
  (`sl_failures` → `fetch_failures`, :29), `summarize_log.py`, `queue-device.sh`, `test-host.sh` (without the web page
  and board_day checks), `sim.sh`, `contact_sheet.py` (commute sheets removed), `fetch_deps.sh`, `pinned_deps.cmake`,
  `deps.txt`, `check_purity.py`, `make_fonts.sh`, `font_deps.txt`, `fix_font_cmaps.py`, `tabular_digits.py`,
  `copy_chars.py`, `icon_chars.py`, `check_glyphs.py`, `check_roles.py`, `check_layout.py`; `tests/tools/`
  (`log_dump_test.py`, `device_run_test.py`, `check_purity_test.sh`); from M `boot_version.py`
- Create: `firmware/tools/tests/serial_port_test.sh`, `firmware/tools/tests/boot_version_test.sh`
- Modify: `.gitignore` (`firmware/components/ui_kit/src/ui/boot_version.inc`)
- Create: `docs/DEVELOPMENT.md` (commands, the port rule, the queue)

**Interfaces:**
- Produces: `firmware/tools/device.sh build|flash|monitor|logs|run` with `build_dir=firmware/build/idf` (so
  `idf.py fullclean` can't delete `build/esp`, `build/deps`, `build/fonts`), `WORKOUT_ESP_DIR` default
  `"$shared_build_dir/esp"` (queue jobs run in a fresh worktree), `WORKOUT_TEST_BUILD=1` → `build/device-test/`;
  `serial_port.sh` `read_serial_port` (prints `/dev/cu.usbserial-16` or exits 1; `WORKOUT_DEV_DIR` overrides `/dev`
  for tests); `shared_build_dir` = the main checkout's `firmware/build`; `boot_version.py build|flash|commit
  <state.json>` writing `firmware/components/ui_kit/src/ui/boot_version.inc`, counting as slices only `components/*`
  folders that hold a `CMakeLists.txt`.

```
nvs,      data, nvs,      0x9000,   0x10000
otadata,  data, ota,      0x19000,  0x2000
phy_init, data, phy,      0x1b000,  0x1000
ota_0,    app,  ota_0,    0x20000,  0x500000
ota_1,    app,  ota_1,    0x520000, 0x500000
coredump, data, coredump, 0xa20000, 128K
art,      data, 0x40,     0xa40000, 0xc0000
journal,  data, littlefs, 0xb00000, 0x400000
log,      data, 0x41,     0xf00000, 0x100000
```
(`littlefs` = subtype 0x83 in 5.5.1, `gen_esp32part.py:89`; nvs, otadata, phy, ota, coredump and log keep S's
offsets.)

- [ ] **Step 1: Write the failing tool tests.** `serial_port_test.sh` (temp `WORKOUT_DEV_DIR`): only
  `cu.usbserial-16` → prints `/dev/cu.usbserial-16`, exit 0; `-16` and `-110` → prints `/dev/cu.usbserial-16`, exit
  0; only `-110` → exit 1, message contains `/dev/cu.usbserial-16`; `ESPPORT=/dev/cu.usbserial-110` with -16 present
  → exit 1. `boot_version_test.sh` (temp tree: 2 component folders with CMakeLists.txt, 3 `.cpp`): build with no
  state → `0.0.0`; flash+commit → `1.0.0`; add a `.cpp` → `1.1.0`; unchanged → `1.1.1`; add a folder with only a
  README → `1.1.2`; add a folder with a CMakeLists.txt → `2.0.0`.
- [ ] **Step 2: Run them; they fail** (`bash firmware/tools/tests/serial_port_test.sh` → missing file).
- [ ] **Step 3: Copy and edit the tools and config** per the copy map and the Interfaces above; `device.sh` calls
  `boot_version.py build` before `idf.py build`, `flash` before flashing, `commit` after a successful flash (M
  `device.sh:77,86,88`).
- [ ] **Step 4: Run the tool tests and `firmware/tools/tests/tools/*`; they pass.**
- [ ] **Step 5: Configure once:** `firmware/tools/device.sh build` (placeholder main) → resolves every pinned
  component, writes `firmware/dependencies.lock`, builds the partition table. Expected: success.
- [ ] **Step 6: Stage** (`git add firmware/CMakeLists.txt firmware/sdkconfig.* firmware/partitions.csv firmware/main
  firmware/tools firmware/dependencies.lock .gitignore docs/DEVELOPMENT.md`) — message `build: firmware skeleton,
  config and tools (port pinned to usbserial-16)`.

### Task 2: Generic slices, ui_kit and the host test harness

**Files:**
- Create (copy from S, cuts per the copy map): `firmware/components/{shared,copy,calendar,local_time,logbook,network,demo,ui_kit}/`
  — `ui_kit` whole and unchanged here (check_glyphs/check_roles read its fonts, icons and the copy table; board needs
  its tap guard); `calendar` = only `include/calendar/date.h`, `src/model/date.cpp`, CMakeLists; `demo` without
  `demo_transit_source.*`
- Create: `firmware/tests/host/` (S's CMakeLists minus :45-51, `main_test.cpp`, `smoke_test.cpp`, `fakes/`, tests for
  `shared`, `copy`, `local_time`, `logbook`, `network`, `ui_kit`; **no** calendar tests — S's cover the dropped
  lunar/birthday code)
- Modify: `firmware/tools/check_purity.py` `FEATURE_SLICES` = the slices present; each copied slice's `README.md`

**Interfaces:**
- Produces (as S): `shared::Result<T>`, `shared::MainLoop`, `shared::KvStore`, `shared::start_nvs()`,
  `network::NetworkService`, `network::EspWifiRadio`, `network::make_default_device_name(std::string_view id4)`,
  `local_time::ClockService`, `logbook::start_logbook()`, `logbook::EventLog::note_fetch_failure` (renamed),
  `copy::get_copy(CopyId, Language)`.
- New copy rows (English in all three columns): `tab_home` `HOME`, `tab_routines` `ROUTINES`, `tab_stats` `STATS`,
  `tab_music` `MUSIC`, `tab_settings` `SETTINGS`, `boot_heading` `SIBYL SYSTEM OS`.

- [ ] **Step 1: Failing tests:** `get_copy(CopyId::tab_home, Language::en) == "HOME"` … `tab_settings ==
  "SETTINGS"`, `boot_heading == "SIBYL SYSTEM OS"`; `make_default_device_name("3456") == "SIBYL-3456"`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Make the cuts and add the rows:** rename `note_sl_failure` and the log record (`fetch_failures = 6`,
  text "fetch failures"); prefix `SIBYL-`; `local_time` REQUIRES `calendar`.
- [ ] **Step 4: Run** `firmware/tools/test-host.sh` and `check_purity.py` → pass, sanitizers clean.
- [ ] **Step 5: Device compile check:** `firmware/tools/device.sh build` → success (adapters such as `EspWifiRadio`
  and SNTP compile only here).
- [ ] **Step 6: Stage** — message `feat: generic firmware slices, ui kit and host tests`.

### Task 3: Board, the thin app core, serial commands, boot heading

**Files:**
- Create: `firmware/components/board/` (S whole, incl. its `idf_component.yml`; remove the board pins from
  `main/idf_component.yml`; Kconfig symbols `WORKOUT_*`; `REQUIRES app` stays, now the new app)
- Create: `firmware/components/app/` with `include/app/app.h` (`AppPorts`, `start_app`), `include/app/model/{start_plan,page_stack,serial_command}.h`,
  `src/model/{start_plan,page_stack,serial_command}.cpp` (S's; `serial_command` keeps `tap`, `drag`, `tap-text`,
  `type`, `wifi-join`, `memory`, and `erase-user-data` under `WORKOUT_TEST_COMMANDS`; drops `refresh`, `qr-url`,
  `sl-fail`, `art-day`, `art-snapshots`, `seed-*`, `clock-jump`, `soak`), `include/app/serial_dispatch.h` +
  `src/ui/serial_dispatch.cpp` (S's, trimmed to those commands; S :13-25 commute includes gone),
  `include/app/find_label.h` + `src/ui/find_label.cpp`, `include/app/ui/safe_start_view.h` + `src/ui/safe_start.cpp`
- Create: `firmware/components/ui_kit/include/ui_kit/model/boot_heading.h`, `src/model/boot_heading.cpp`,
  `include/ui_kit/ui/boot_screen.h`, `src/ui/boot_screen.cpp` (the only file that includes `boot_version.inc`, M
  :24-29 pattern; plain heading screen)
- Test: `firmware/tests/host/app/{start_plan_test,page_stack_test,serial_command_test}.cpp`,
  `firmware/tests/host/ui_kit/boot_heading_test.cpp`

**Interfaces:**
- Produces: `std::string ui_kit::make_boot_heading(std::string_view version)` → `"SIBYL SYSTEM OS V" + version`
  (copy row `boot_heading`); `lv_obj_t* ui_kit::make_boot_screen(lv_obj_t* parent)`;
  `struct app::AppPorts { network::NetworkService& network; shared::KvStore& store; local_time::ClockService& clock;
  logbook::EventLog& event_log; app::StartMode start_mode; }`; `void app::start_app(const app::AppPorts&)`
  (defined in Task 6); `bool app::should_start_wifi(app::StartMode)`; S's `get_crash_start_mode`,
  `next_crash_count`, `parse_serial_command`, `start_serial_dispatch`, `run_serial_command` (trimmed).

- [ ] **Step 1: Failing tests:** `make_boot_heading("0.0.0") == "SIBYL SYSTEM OS V0.0.0"`, `make_boot_heading("1.2.3")
  == "SIBYL SYSTEM OS V1.2.3"`; `parse_serial_command("sl-fail 9140 on")`, `("seed-commute in 5")`, `("qr-url")` →
  unknown; `parse_serial_command("tap 240 240")` → tap; S's start_plan tests unchanged (three crashes in the window →
  safe start); `should_start_wifi(StartMode::safe) == false`, `should_start_wifi(StartMode::normal) == true`.
- [ ] **Step 2: Run** host tests → FAIL.
- [ ] **Step 3: Copy board and the app core; write `boot_heading` and `boot_screen`.**
- [ ] **Step 4: Run** host tests and `check_purity.py` → pass.
- [ ] **Step 5: Device compile check:** `firmware/tools/device.sh build` → success.
- [ ] **Step 6: Stage** — message `feat: board, app core, serial commands and the boot heading`.

### Task 4: The five-tab frame and its icons

**Files:**
- Create: `firmware/components/app_shell/` (`include/app_shell/frame.h`, `src/ui/frame.cpp` from S, minus weather
  row, `EventArt`, event band; new `include/app_shell/model/app_tabs.h`, `src/model/app_tabs.cpp`)
- Modify: `ui_kit/include/ui_kit/widgets.h` `TabGlyph {none, home, routines, stats, music, settings}`;
  `ui_kit/src/ui/tab_bar.cpp` glyph → icon; `ui_kit/include/ui_kit/icons.h` (Material Symbols Rounded `home`,
  `format_list_bulleted`, `bar_chart`, `music_note`, `tune`)
- Regenerate: `ui_kit/src/ui/fonts/font_icon_tab*.c` with `firmware/tools/make_fonts.sh` (inputs local)
- Test: `firmware/tests/host/app_shell/app_tabs_test.cpp`

**Interfaces:**
- Produces: `enum class app_shell::AppTab { home, routines, stats, music, settings };`
  `struct app_shell::AppTabSpec { AppTab tab; copy::CopyId label; };`
  `std::span<const app_shell::AppTabSpec> app_shell::get_app_tabs();` (five, in that order);
  `app_shell::make_frame(FrameView)` with `FrameView::selected_tab` (`AppTab`) and `FrameView::on_tab(AppTab)`;
  `frame.cpp` maps each spec to a `ui_kit::TabItem` with its `TabGlyph`.

- [ ] **Step 1: Failing test:** `get_app_tabs()` has 5 specs; `get_copy(spec.label, Language::en)` in order =
  `HOME, ROUTINES, STATS, MUSIC, SETTINGS`; tabs in order `home … settings`.
- [ ] **Step 2: Run** host tests → FAIL.
- [ ] **Step 3: Write app_tabs, the frame mapping, the glyphs and icons; run `make_fonts.sh`.**
- [ ] **Step 4: Run** host tests (incl. `check_glyphs.py`, `check_roles.py`) → pass.
- [ ] **Step 5: Stage** — message `feat: the five-tab app frame`.

### Task 5: Wi-Fi-only first-run setup

**Files:**
- Create: `firmware/components/setup/` (`src/ui/{wifi_list,wifi_password,wifi_unusable,setup_parts}.cpp`, trimmed
  `include/setup/setup_views.h` = S :86-170 without language and clock_waiting; `setup_parts` without
  `get_target_value`, `get_weekday_copy`; REQUIRES copy, shared, ui_kit, lvgl only)
- Create: `firmware/components/app/include/app/model/setup_flow.h`, `src/model/setup_flow.cpp`,
  `src/ui/setup_controller.{h,cpp}` (Wi-Fi parts of S `setup_controller.cpp` as the pattern)
- Test: `firmware/tests/host/app/setup_flow_test.cpp`

**Interfaces:**
- Produces: `enum class app::SetupStep { wifi_list, wifi_password, wifi_unusable, joining, done };`
  `struct app::SetupState { SetupStep step; bool is_clock_synced; };`
  `SetupEvent` = variant of `boot_without_network`, `boot_with_network`, `network_picked{bool is_locked}`,
  `password_entered`, `join_done{network::JoinResult result}`, `join_timed_out`, `back`;
  `app::SetupState app::next_setup_state(app::SetupState, const app::SetupEvent&)` (pure);
  `inline constexpr std::uint32_t app::kJoinTimeoutMs = 20000;` — the controller posts `join_timed_out` when
  `joining` lasts that long. (`network::JoinResult` = S's `{connected, wrong_password, failed}`.)

- [ ] **Step 1: Failing tests:** `boot_with_network` → `joining`; then `join_done{connected}` → `done`;
  `boot_without_network` → `wifi_list`; `network_picked{true}` → `wifi_password`; `network_picked{false}` →
  `joining`; `password_entered` → `joining`; `join_done{wrong_password}`, `join_done{failed}` and `join_timed_out`
  each → `wifi_unusable`, then `back` → `wifi_list`; `{joining, is_clock_synced=false}` + `join_done{connected}` →
  `done` (Review Focus 3).
- [ ] **Step 2: Run** host tests → FAIL.
- [ ] **Step 3: Implement `next_setup_state`, the controller and the trimmed views.**
- [ ] **Step 4: Run** host tests, `check_purity.py` → pass.
- [ ] **Step 5: Stage** — message `feat: Wi-Fi first-run setup`.

### Task 6: app_main, start_app and the simulator

**Files:**
- Create: `firmware/main/app_main.cpp` (S's start order, copy map §main, commute lines removed; the boot screen shows
  until `start_app` runs; safe start: `should_start_wifi` false → no radio)
- Create: `firmware/components/app/src/ui/start_app.cpp`, `app_controller.{h,cpp}` (new: setup controller until
  `done`, then `make_frame` with HOME selected; each tab an empty content area; tab taps switch the selection)
- Create: `firmware/sim/` per the copy map §sim, with these edits: `sim_scenarios.cpp` without `sim_app.h`, commute
  and favourites (:3,21-23,88-104); `sim_tab_check.cpp` on the five `AppTab`s (:231-238); scenario `start_up`
  rewritten on `make_boot_screen`; `setup` and `app` rewritten on the demo radio; `sim_app.h` replaced by a small
  `sim_app.h` that calls `app::start_app` with demo ports
- Modify: `firmware/tools/sim.sh` (binary `sibyl_sim`, title, contact sheet list); keep its commands `run | list |
  shots | shot <scenario> | walk` (drop `web`) and its output folder `firmware/build/sim-shots`
- Modify: copy table — prune rows no kept code, tool or test uses; edit `check_glyphs.py` RING_ROWS/GO_ROWS to match

**Interfaces:**
- Consumes: Task 3 `AppPorts`, `make_boot_screen`, `should_start_wifi`; Task 4 `make_frame`, `get_app_tabs`; Task 5
  setup controller.
- Produces: `void app::start_app(const app::AppPorts&)`; scenarios `smoke`, `ui_kit`, `start_up`, `app_states`,
  `setup`, `app`.

- [ ] **Step 1: Failing sim checks:** `firmware/tools/sim.sh shot app` (demo radio with a saved network) ends on the
  frame, HOME selected, and `sim_tab_check` taps each of the five tabs and finds its label; `shot setup` (no saved
  network) shows the list, the password page for a locked network, and the unusable page after a demo join failure;
  `shot start_up` shows a heading matching `^SIBYL SYSTEM OS V\d+\.\d+\.\d+$`; `sim_text_check` finds no clipped text.
- [ ] **Step 2: Run** `firmware/tools/sim.sh shots` → FAIL.
- [ ] **Step 3: Write `app_main.cpp`, `start_app`, `app_controller`; copy and edit the sim; prune the copy table.**
- [ ] **Step 4: Run** `firmware/tools/sim.sh shots` and `firmware/tools/test-host.sh` → pass; look at the shots in
  `firmware/build/sim-shots/` (Read tool): five tabs, the setup pages, the heading.
- [ ] **Step 5: Run** `firmware/tools/device.sh build` → success; `summarize_log.py` names `sibyl_os.bin`.
- [ ] **Step 6: Stage** — message `feat: app start, tab frame and simulator`.

### Gate before Task 7

The device queue runs a committed HEAD. If the owner has allowed commits, Tasks 1–6 are committed (branch
`firmware-base`) and Task 7 runs. If not, stop here, put "waiting on the owner: commit Tasks 1–6 (messages staged)"
in `docs/RESUME.md`, and end.

### Task 7: On the board

**Files:**
- Modify: `docs/DEVELOPMENT.md` (what the boot log shows), `ARCHITECTURE.md` (components table, incl. the `calendar`
  slice), the spec's "Firmware slices" (add `calendar`: date helpers, from S), `docs/HANDOFF.md` ("Copied so far"),
  `firmware/README.md`

- [ ] **Step 1: Flash through the queue:** `firmware/tools/queue-device.sh flash` → success; `version.json` in the
  shared build folder's `device-out/` says `1.0.0`.
- [ ] **Step 2: Read the boot log through the queue:** `firmware/tools/queue-device.sh monitor 60` → the boot heading
  `SIBYL SYSTEM OS V1.0.0`, S's saved-networks line (`saved Wi-Fi: NVS network/wifi: none` or `… N network(s)`, never a
  name), no crash record. Either Wi-Fi outcome is fine: with a saved network the log shows S's join lines and the
  frame; with none, setup.
- [ ] **Step 3: Owner step (only if setup shows and the owner is at the board):** the owner picks the home network and
  types the password; the log shows S's "connected" line (no name) and the clock line; the frame shows. Owner away →
  note it in `docs/RESUME.md` and stop.
- [ ] **Step 4: Update the docs listed above.**
- [ ] **Step 5: Stage** (commit if allowed) — message `docs: firmware base on the board`.
