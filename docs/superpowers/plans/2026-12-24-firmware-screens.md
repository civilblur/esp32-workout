# Firmware screens (plan 3c) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The remaining tabs from the device mockups on the board: SETTINGS (training values, weight chips and
handles, the DARK | LIGHT theme kept across restarts, Wi-Fi, About), ROUTINES with the routine and exercise editors
(own exercises, E16), STATS computed on the device from its own journal, and MUSIC with the session's media bar as a
shell over a media port that Home Assistant (plan 6) will fill.

**Architecture:** Builds on plan 3b (`2026-12-24-firmware-domain.md`): every edit is a set of `journal::Record`s
written through `history::TrainingStore::save` in one append; editors work on a pure draft (`routines::RoutineDraft`)
and write nothing until SAVE; stats are pure functions of `TrainingState`; screens are built from plain views by
controllers in `app`, and new drawn parts (point chart, group bar, play ring, volume bar) are ui_kit widgets.

**Tech Stack:** ESP-IDF 5.5.1, C++23, LVGL 9.2.2, doctest, SDL2 sim.

**Spec:** `docs/REQUIREMENTS.md` (R1–R7, E1–E16, H2, T1–T3, A2, A2a, A12), `docs/mockups/STATS-AUDIT.md` (approved
stats views), `docs/DESIGN-LANGUAGE.md` ("Settings rows", "Saving edits", "Close or back", "Keyboard", "Media
controls", "Muscle group colours"), the design spec (`docs/superpowers/specs/2026-12-24-workout-app-design.md`:
"Variants", "Dumbbell view", "Settled after the builder check"), and the device mockups
`docs/mockups/project/{Routines,RoutineEdit,RoutineEditAdd,ExerciseEdit,Stats,Music,Settings,Keyboard,LightRoutines,
LightSettings}.dc.html` (markup and script values; never open a browser). Where a mockup and DESIGN-LANGUAGE
disagree, the mockup wins. Paths are relative to `firmware/` unless they start with `docs/` or `protocol/` (repo
root); `tools/` is `firmware/tools/`, run from the repo root as `firmware/tools/…`.

## Global Constraints

- Every Global Constraint of plans 1, 3a and 3b stands (read 3b's section: never lose a logged set, records as the
  protocol's envelope with times in ms and the R9 bump, what counts (`is_set_counted`, `is_session_counted`), days,
  grams, the ui_kit names on main (`ButtonStyle::filled` is this plan's "primary", tones for colours), pure view
  headers with widget specs in `ui_kit/widget_specs.h` and LVGL functions in `*_screen.h`/`*_page.h`, new glyphs as
  Material Symbols icons plus `make_fonts.sh`, views and controllers, `check_roles.py`, dark and light shots, GLOSSARY
  first).
- Work on branch `firmware-screens`, made from `main` after plan 3b is merged; when done and reviewed, merge to `main`
  and push.
- Commands: `firmware/tools/test-host.sh`, `firmware/tools/sim.sh shots`, `SIM_LIGHT=1 firmware/tools/sim.sh shots`
  (each "0 failed"), `firmware/tools/device.sh build`. The board only in Task 12.
- Editor pages (routine, exercise, chips, handle) save with a `SAVE` button only, in the page header at its right end:
  a `ui_kit::line` holding `Unsaved changes` (`Role::label`, `Tone::quiet`) and SAVE (`make_button`,
  `ButtonStyle::filled`, content width), pinned with `place_in_bar(…, BarPlace::end)` (no hand placement in the
  slices); while there are unsaved changes the header says `Unsaved changes`; back with unsaved changes asks first (confirm `Discard changes?` / `DISCARD`). One
  SAVE writes every record of the page in one `TrainingStore::save` (one append). A failed save keeps the page, its
  edits and shows `Not saved. Try again` in `warn` under the header.
- Deleting is a hidden version of the record; logged sets are never touched. Hidden exercises and routines leave the
  pickers, HOME and the session list; their sets still count in the heat map and STATS.
- Settings rows (DESIGN-LANGUAGE "Settings rows"): name left (`body`), value right; `−/+` in the row on the 44 px grid
  `44 76 44`; a list or page ends in `›`. Rows for features of later plans (screen brightness, dim, sleep, presence,
  Home Assistant, server) are left out until those plans.
- Device-only settings (theme, the last STATS choices) live in NVS namespace `app`; training values, chips and handles
  are records (the web app edits them too, plan 5).
- Network names are shown as given (`item`/`body`, never a role that upper-cases) and never logged.

## Review Focus

1. **Leaving an editor:** back after a change asks before discarding; CANCEL keeps every edit; nothing is in the
   journal until SAVE, and SAVE writes the routine and its changed exercises in one append; a refused save
   (`storage_full`, `busy`) keeps the page and its edits. (Pinned: Task 5 `routine_draft_test`; Task 6 sim
   `routine_edit.discard`, `routine_edit.save_failed`.)
2. **Deleting an exercise or a routine:** logged sets stay; HOME, the session list and the add layer stop offering it;
   the rotation drops a deleted routine; STATS and the heat map still count its sets. (Pinned: Task 5
   `routine_draft_test.delete_*`; Task 7 sim `exercise_edit.delete`; Task 8
   `stats_test.hidden_exercise_still_counts`.)
3. **STATS with little or much data:** an exercise with no sets in the range shows the empty line, one point shows no
   CHANGE, ALL with 150 sessions draws one point per month (over 100 sessions, as the server's R21) without reps
   labels and without overlap; points sit by date, so a gap in training shows as a gap; ranges are whole Monday weeks
   as the server's, so the device and the web agree. (Pinned: Task 8 `stats_test`; Task 9 sim `stats.empty`, `stats.all`.)
4. **The theme across a restart:** LIGHT chosen in Settings repaints the current screen at once and is still LIGHT
   after the app restarts; the muscle colours and pictures follow it. (Pinned: Task 1 sim `settings.theme_persists`.)
5. **Steppers at their limits:** weekly target 1–7, remind after 2–14, heads-up 0 (`Off`) up to remind after − 1,
   sets 1–10, reps 1–100, rest 0–10:00 in 15 s steps, chip counts 0–40: `−`/`+` disable at the ends and nothing
   outside is ever written. (Pinned: Task 1 `settings_rules_test`, Task 5 `routine_draft_test.limits`.)

---

### Task 1: SETTINGS, the theme and About

**Files:**
- Create: `components/settings/{CMakeLists.txt,include/settings/model/settings_rules.h,src/model/settings_rules.cpp,
  include/settings/ui/{settings_view,settings_page}.h,src/ui/{settings_page,about_page,settings_view_copy}.cpp}`,
  `components/app/src/ui/settings_controller.{h,cpp}`, `sim/scenarios/sim_scenarios_settings.cpp`
- Modify: `components/app/src/ui/app_controller.cpp`, `main/app_main.cpp` (theme before the first screen),
  `sim/sim_app.{h,cpp}` (`AppStart::is_light`, `AppStart::keeps_stores`), `components/copy/include/copy/copy_table.inc`, `docs/GLOSSARY.md`
- Test: `tests/host/settings/{settings_rules_test,settings_view_copy_test}.cpp`

**Interfaces:**
- Consumes: `TrainingSettings`, `TrainingStore::save`, `ui_kit::make_stepper` (3b Task 7), the 3a list rows
  (`make_grouped_list`, `add_list_row`, `add_row_value`) and `make_segmented`, `ui_kit::set_appearance` (tokens.h),
  the boot version text (`ui_kit/model/boot_heading.h`).
- Produces:
  - `settings_rules.h`: `struct StepLimits { int32_t min; int32_t max; };` `StepLimits get_weekly_target_limits()`
    (1, 7), `get_remind_after_limits()` (2, 14), `get_heads_up_limits(int32_t remind_after)` (0, remind_after − 1);
    `TrainingSettings step_setting(TrainingSettings, SettingKey, int32_t delta)` (`enum class SettingKey {
    weekly_target, remind_after, heads_up };` clamps; lowering remind after lowers heads-up with it).
  - `enum class Theme { dark, light };` `Theme read_theme(const shared::KvStore&)` (key `theme`, `"dark"`/`"light"`,
    default dark), `shared::Result<void> write_theme(shared::KvStore&, Theme)` (through `write_if_changed`).
  - `SettingsView` (sections of rows: `enum class RowKind { stepper, link, segmented };` each row: label, value, can
    less/more, options and selected, callbacks) and `void fill_settings(lv_obj_t* content, const SettingsView&)`;
    `void update_settings(lv_obj_t* content, const SettingsView&)` (values in place, no rebuild; both in
    `settings_page.h`, the view header stays pure). A stepper row is `add_list_row` (empty value) + `add_row_value` +
    `make_stepper` (`is_wide`: the `44 76 44` grid); a segmented row the same with `make_segmented` at content width.
    The tab's list scrolls with the 2 px thumb at x 470 that `make_scroll_column` draws (the frame's own
    `set_content_scrolls` has no thumb): build the list in a scroll column whose sides are not inset twice.
  - Sections and rows (Settings.dc.html, the left-out rows dropped): TRAINING — Weekly target (`2 days`), Remind after
    (`3 days`), Heads-up (`1 day`, 0 = `Off`); EQUIPMENT — Weight chips (`<sum of counts> chips` ›, Task 2), Handles
    (`<n> handles` ›, Task 2); SCREEN — Theme `DARK | LIGHT`; CONNECTIONS — Wi-Fi (the joined network's name, or
    `Not connected` ›, Task 3); SYSTEM — About (`V<x.y.z>` ›).
  - Stepper writes: the controller applies the step to the view at once and writes one `settings` record 1500 ms
    after the last tap (a new tap restarts the wait; leaving the tab writes at once). `busy` (a set being logged) →
    the same write again 1500 ms later; any other failure → the rows go back to the stored values and the section
    shows `save_failed` in `Tone::warn` until the next tap.
  - Theme: read before the first screen, which is the boot screen: `app_main` reads it with a short-lived
    `shared::NvsKvStore{"app"}` right after `start_nvs()` and before `show_boot_screen()`; `start_sim_app` before its
    boot screen. A tap on the other segment writes it, calls `set_appearance` and rebuilds the current screen.
  - `sim::AppStart` gains `bool is_light = false` and `bool keeps_stores = false` (start again on the memory stores
    and memory journal of the previous `start_sim_app`, as after a restart).
  - About page (Pairing header `About`, back → Settings): `SIBYL SYSTEM OS` (`title`), the version `V<x.y.z>`
    (`item`), `about_text` (`body`), `about_device` (`body`, dim).
- Copy (the Heads-up row reuses 3b's `heads_up`, the Wi-Fi row `setup_wifi_title`): `settings_training` "Training",
  `weekly_target` "Weekly target", `remind_after` "Remind after", `unit_days` "{0} days", `unit_day` "1 day", `off`
  "Off", `settings_equipment` "Equipment", `weight_chips` "Weight chips", `chips_count` "{0} chips", `handles`
  "Handles", `handles_count` "{0} handles", `handles_one` "1 handle", `settings_screen` "Screen", `theme` "Theme",
  `theme_dark` "Dark", `theme_light` "Light", `settings_connections` "Connections", `not_connected` "Not connected",
  `settings_system` "System", `about` "About", `about_name` "SIBYL SYSTEM OS", `save_failed` "Not saved. Try again", `about_text` "Sibyl System training
  terminal. It records every set, measures each week against its target and names the routine that comes next.",
  `about_device` "A training log on a Guition ESP32-4848S040".
- GLOSSARY: "Theme" (DARK or LIGHT, a device setting kept in NVS; the web app has its own).

Ruling: Settings rows apply at once (the stepper writes one record after 1.5 s quiet); SAVE is for editor pages —
why: the Settings mockup has steppers and no SAVE; DESIGN-LANGUAGE's "no autosave" is about pages of edits — cost if
wrong: a SAVE bar on the Settings tab.
Ruling: rows for later plans' features are left out, not shown disabled — cost if wrong: dead rows to add back.

- [ ] **Step 1: Failing tests:** `settings_rules_test` (each limit; target 7 + 1 stays 7; remind after 3 → 2 with
  heads-up 2 → heads-up 1; heads-up 0 → `Off`); `settings_view_copy_test` (`2 days`, `1 day`, `Off`, `12 chips`,
  `1 handle`). Sim: `settings` (rows at x 20, values right-aligned at 459, stepper buttons on one column, the list
  scrolls with the thumb at x 470); `settings.bottom` (scrolled to SYSTEM); `settings.theme_persists` (tap LIGHT:
  pixel (240, 200) is `#FFFFFF` at once; `stop_sim_app`, start again with `keeps_stores`: still `#FFFFFF`, the boot
  screen too;
  tap DARK: `#0B1016`); `settings.about`; `settings.target` (tap `+` on Weekly target 3 times within 1 s: the row
  shows `5 days`, the journal holds one new `settings` record after 1500 ms, HOME's `/ 5`).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; look at the shots next to
  `Settings.dc.html` and `LightSettings.dc.html`.
- [ ] **Step 5: Commit** `feat: SETTINGS, the theme and About`.

### Task 2: Weight chips and handles

**Files:**
- Create: `components/settings/src/ui/{chips_page,handle_page,handles_page,equipment_view_copy}.cpp`,
  `components/settings/include/settings/ui/equipment_view.h`, `components/settings/include/settings/model/
  equipment_draft.h`, `src/model/equipment_draft.cpp`, `components/app/src/ui/equipment_controller.{h,cpp}`
- Modify: `components/app/src/ui/settings_controller.cpp`, `components/copy/include/copy/copy_table.inc`,
  `sim/scenarios/sim_scenarios_settings.cpp`, `components/ui_kit/include/ui_kit/widgets.h`; create
  `components/ui_kit/src/ui/text_entry_page.cpp` (the first page that types a name)
- Test: `tests/host/settings/equipment_draft_test.cpp`

**Interfaces:**
- Consumes: `WeightChip`, `Handle` and their codecs, `TrainingStore::save`, `make_stepper`, `open_confirm`.
- Produces:
  - `struct TextEntrySpec { std::string label; std::string text; size_t max_bytes; bool is_multi_line = false;
    std::string return_word; std::function<void(std::string)> on_done; std::function<void()> on_back; };`
    `lv_obj_t* ui_kit::open_text_entry_page(const TextEntrySpec&)`: DESIGN-LANGUAGE "Edit" page — `make_page` with no
    title (the Keyboard header `‹ BACK`, copy `back`), the label, `make_text_field` (48 px; multi-line: 3 lines of
    `item`, 86 px, a new `Size` entry), `make_keyboard(KeyboardMode::full, ReturnKey{return_word, …, is_ready})` with
    `pin_keyboard`; `is_ready` holds for 1..`max_bytes` bytes (0..`max_bytes` when the spec allows empty: the note).
    The typed text is the user's: shown in `item`, never upper-cased.
  - `struct ChipsDraft { std::vector<WeightChip> chips; bool is_dirty; };` `ChipsDraft start_chips(const
    TrainingState&)` (visible chips, heaviest first), `void set_chip_count(ChipsDraft&, size_t index, int32_t count)`
    (0–40), `void add_chip(ChipsDraft&, int32_t weight_g, const std::function<journal::RecordId()>& make_id)` (an
    existing weight adds to it), `std::vector<journal::Record> to_chip_records(const ChipsDraft&, const
    TrainingState&, journal::RecordTime)` (changed ones only; count 0 → hidden).
    `struct HandleDraft { Handle handle; bool is_new; bool is_dirty; };` with `start_handle`, setters (weight 0.25 kg
    steps, 0–10 kg; count 1–10), `to_handle_records(const HandleDraft&, const TrainingState&, RecordTime)` (setting
    `is_default` clears it on every other handle with their own records; deleting the default makes the heaviest other
    one default).
  - Chips page (`make_page` titled `Weight chips` + the SAVE group of the Global Constraints): one row per chip — `2.5 kg` (`item`) and a wide count stepper;
    `ADD CHIP` (plain, `kIconAdd`) opens a quick layer with a weight stepper (0.25 kg steps, 0.25–25 kg) and `ADD`.
  - Handles page (Pairing header `Handles`): rows name (`item`) and `1.25 kg · 2` (`body` dim) ›, the default one
    tagged `DEFAULT` (`label` accent); `ADD HANDLE`. Handle page (header back + SAVE): Name › (text entry page,
    1–30 bytes), Weight stepper, Count stepper, Default `NO | YES` segmented, `DELETE HANDLE` (plain dim, confirm
    `Delete <name>?` / `DELETE`; not on a new handle).
- Copy (the Name row reuses `name`): `chip_weight` "{0} kg", `add_chip` "Add chip", `add` "Add", `handle_value`
  "{0} kg · {1}", `default_tag` "Default", `add_handle` "Add handle", `count` "Count", `default_row` "Default", `no`
  "No", `yes` "Yes", `delete_handle` "Delete handle", `delete_named` "Delete {0}?", `delete_action` "Delete" (not `delete`: copy ids are
  `CopyId` enumerators and `delete` is a C++ keyword), `save` "Save", `unsaved` "Unsaved changes", `discard_question`
  "Discard changes?", `discard` "Discard", `new_handle` "New handle"; the failed save reuses Task 1's `save_failed`.

- [ ] **Step 1: Failing tests:** `equipment_draft_test` (count 0 hides on save; adding 2.5 kg to a list with 2.5 kg
  adds to its count; one default after setting another; deleting the default moves it to the heaviest; unchanged
  chips write no record). Sim: `settings.chips` (rows, steppers on one column), `settings.chips.add` (layer, add
  1.25 kg → a new row, `Unsaved changes` shows, SAVE → one append with one record, the row stays), `settings.handles`,
  `settings.handle` (new handle: the name page first, DONE disabled while empty).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots.
- [ ] **Step 5: Commit** `feat: weight chips and handles in Settings`.

### Task 3: The Wi-Fi page

**Files:**
- Create: `components/settings/src/ui/wifi_page.cpp`, `components/settings/include/settings/ui/wifi_view.h`,
  `components/app/src/ui/wifi_settings_controller.{h,cpp}`
- Modify: `components/app/src/ui/setup_controller.{h,cpp}` (a settings mode; the 3a carry-overs below),
  `components/copy/include/copy/copy_table.inc`, `sim/scenarios/sim_scenarios_settings.cpp`,
  `sim/scenarios/sim_scenarios_setup.cpp`
- Test: `tests/host/network/wifi_credentials_test.cpp` (the multibyte case)

**Interfaces:**
- Consumes: `network::NetworkService` (link, scan, join, saved networks), setup's list and password pages (3a).
- Produces:
  - Wi-Fi page (Pairing header `Wi-Fi`, back → Settings): `JOINED` label and a row with the joined network's name
    (`item`, as given, cut with `…`) and its signal glyphs; a tap → confirm `Forget <name>?` / `FORGET`
    (destructive), then the device leaves it and the row is gone. `SAVED` label and the other saved networks (tap →
    join, the row shows `Joining…` dim). `JOIN ANOTHER NETWORK` (plain) → setup's network list in settings mode: its
    header has a back chevron to this page; a successful join returns here; a refused password follows 3a's flow.
  - `SetupController` settings mode: `start_from_settings(std::function<void()> on_back, std::function<void()>
    on_joined)`; the first-run flow is unchanged.
  - Forget is the existing `network::NetworkService::erase_saved_network(ssid)` (no new call): it forgets the network
    at once and, when it is the joined one, leaves it and auto-joins the other saved networks (none: the link is
    `no_credentials`; the app stays on Settings, it never reopens the first-run setup). A failed write shows
    `save_failed`.
  - `NetworkService` has one `on_link_changed`; the AppController already holds it (and SetupController chains the
    previous one): the Wi-Fi page's controller chains the same way and restores the previous callback when it closes.
  - **3a carry-overs (Wi-Fi):** `network::is_wpa_password` gets a multibyte test (8–63 bytes, not characters: `"åååå"`
    is 8 bytes and valid, 63 `å` is 126 bytes and invalid); the open network's `Joining…` row is found by its network
    name, not its index, so after a re-scan TRY AGAIN labels the right row (a setup sim check: re-scan with the list
    order changed, the row named Joining… is the joined network's); fix `-Wmissing-field-initializers` in
    `setup_controller.cpp` (name every field).
- Copy: `joined` "Joined", `saved_networks` "Saved", `join_another` "Join another network", `forget_named`
  "Forget {0}?", `forget` "Forget"; a joining row reuses 3a's `wifi_joining`.

Ruling: the Wi-Fi page reuses setup's list and password pages in a settings mode instead of new pages — cost if wrong:
two pages to fork later.

- [ ] **Step 1: Failing tests:** the `is_wpa_password` multibyte cases; the setup re-scan check above. Sim:
  `settings.wifi` (Hemma joined: the row shows `Hemma` not upper-cased; the forget confirm; after FORGET the joined
  section is empty and the status bar's clock stays); `settings.wifi.join` (JOIN ANOTHER NETWORK → the list with a
  back chevron; back → this page); the app log has no network name.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; `firmware/tools/sim.sh walk setup.join` → ok.
- [ ] **Step 5: Commit** `feat: the Wi-Fi page in Settings`.

### Task 4: ROUTINES

**Files:**
- Create: `components/routines/include/routines/ui/{routines_view,routines_page}.h` (the view header pure),
  `components/routines/src/ui/routines_page.cpp`,
  `components/app/include/app/ui/routines_view_copy.h`, `components/app/src/ui/routines_view_copy.cpp`,
  `components/app/src/ui/routines_controller.{h,cpp}`,
  `sim/scenarios/sim_scenarios_routines.cpp`
- Modify: `components/routines/CMakeLists.txt`, `components/app/src/ui/app_controller.cpp`,
  `components/copy/include/copy/copy_table.inc`, `components/copy/include/copy/time_text.h` +
  `src/model/time_text.cpp` (`to_days_ago_text`)
- Test: `tests/host/app/routines_view_copy_test.cpp`, `tests/host/copy/time_text_test.cpp`

**Interfaces:**
- Consumes: `TrainingState`, `suggest_next`, `make_muscle_icon`, `get_variant_tag`.
- Produces:
  - `std::string copy::to_days_ago_text(int32_t days)`: 0 `Today`, 1 `Yesterday`, 2–13 `{n} days ago`, ≥ 14
    `{n / 7} weeks ago`.
  - `struct RoutineRow { journal::RecordId id; std::string name; std::string next_tag; std::string detail;
    std::string last_done; std::vector<MuscleGroup> primary, secondary; };` `struct RoutinesView { std::vector<
    std::string> rotation_tags; int32_t next_tag_index = -1; std::vector<RoutineRow> rows; std::function<void(
    journal::RecordId)> on_row; std::function<void()> on_add; };` `RoutinesView make_routines_view(const
    history::TrainingState&, const std::optional<suggestion::Suggestion>&, calendar::Date today)`: rotation tags
    interleaved
    (for each variant round, each rotation routine's tag: `A1 B1 A2 B2`; a routine without variants once per round,
    its name's short name), the suggestion's tag marked; rows of visible routines (rotation order first, then by
    name); `detail` = `<type> · variants A1, A2` or `<type> · no variants`, `<type>` = the type key's copy row
    (`full_body` → `type_full_body` "Full body", `push`, `pull`, `legs`, `upper`, `lower`) or the stored text as
    given for any other type (the protocol fixture's `strength`); `last_done` = `to_days_ago_text` of the last counted
    session's `day` and the variant tag (`2 days ago · A1`) or `Never` (the existing `never` row).
  - `void fill_routines(lv_obj_t* content, const RoutinesView&)` (Routines.dc.html: ROTATION label + the tags
    joined by ` → ` in `body`, the next in `accent_text`; rows 12 px padding, muscle icon `both` 29 px, name `item`
    with `NEXT: B1` (`label`, accent) beside it, the detail `body` dim; LAST DONE label and value right; `›`;
    `ADD ROUTINE` (plain, `kIconAdd`) at the bottom right). A row → the routine editor (Task 6); ADD ROUTINE → the
    editor on a new routine.
- Copy: `rotation` "Rotation", `next_tag` "Next: {0}", `variants_list` "{0} · variants {1}", `no_variants`
  "{0} · no variants", `last_done` "Last done", `add_routine` "Add routine", `yesterday`
  "Yesterday", `days_ago` "{0} days ago", `weeks_ago` "{0} weeks ago", `type_full_body` "Full body", `type_push`
  "Push", `type_pull` "Pull", `type_legs` "Legs", `type_upper` "Upper", `type_lower` "Lower".

Ruling: a routine row opens its editor; routines start from HOME (the card or OTHER ROUTINE) — the mockup's editor
header goes back to ROUTINES and has no START — cost if wrong: a START button in the editor.
Ruling: the rotation is shown, not edited, on the device (the web app edits it); a new routine joins no rotation —
cost if wrong: a rotation page later.

- [ ] **Step 1: Failing tests:** `to_days_ago_text` cases; `routines_view_copy_test` (seeds + demo history: tags
  `A1 B1 A2 B2`, the suggestion's marked; Routine B row `NEXT: B1`, `Full body · variants B1, B2`; a state with B done 4
  days
  ago in variant 1 → `4 days ago · B2`; A never done → `Never`; a hidden routine absent; no rotation → no tags; a
  routine of type `strength` → `strength · no variants`). Sim:
  `routines` (rows at x 20, chevrons at 459, ADD ROUTINE
  right-aligned at 459), `routines.empty_rotation`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots next to `Routines.dc.html`,
  `LightRoutines.dc.html`.
- [ ] **Step 5: Commit** `feat: ROUTINES`.

### Task 5: The routine draft (pure)

**Files:**
- Create: `components/routines/include/routines/model/routine_draft.h`, `src/model/routine_draft.cpp`
- Modify: `docs/GLOSSARY.md`
- Test: `tests/host/routines/routine_draft_test.cpp`

**Interfaces:**
- Consumes: `Routine`, `RoutineEntry`, `Exercise`, `Rotation`, the codecs. No `history` types: `routines` sits below
  `history` (3b Global Constraints), so the draft takes spans.
- Produces:
  - `struct EntryRef { int32_t block = -1; int32_t index = 0; };` (block −1 = the main list, which holds the variant
    block as one item when `variant_position ≥ 0`; block ≥ 0 = that variant.)
  - `struct RoutineDraft { routines::Routine routine; std::vector<exercises::Exercise> exercises; bool is_new = false;
    bool is_dirty = false; std::optional<EntryRef> last_moved; bool is_deleted = false; };` (`exercises`: copies of
    the exercises this draft changed or created.)
  - `RoutineDraft start_draft(std::span<const Routine>, std::optional<journal::RecordId> routine_id,
    std::string_view new_name, const std::function<journal::RecordId()>& make_id)`.
  - Edits (each sets `is_dirty`): `rename(RoutineDraft&, std::string_view)` (1–40 bytes), `set_type`, `add_entry(…,
    int32_t block, const exercises::Exercise&)` (sets, reps, rest from the exercise), `remove_entry(…, EntryRef)`,
    `move_item(…, EntryRef, int32_t delta)` (the variant block moves as one main-list item; ends clamp),
    `set_sets/set_reps/set_rest(…, EntryRef, int32_t)` (1–10, 1–100, 0–600 in 15 s steps), `set_type(…,
    std::string_view key)` (a type key or kept text), `add_variant(…)`,
    `add_new_exercise(…, int32_t block, std::string_view name, make_id)` (dumbbell, primary chest, 8 kg, 3 × 10,
    90 s; the picture key empty), `edit_exercise(…, journal::RecordId, const
    std::function<void(exercises::Exercise&)>&)`
    (the secondary list never holds the primary), `hide_exercise(…, journal::RecordId)` (hidden, and removed from this
    draft's entries), `delete_routine(…)`.
  - `bool can_save(const RoutineDraft&)`: a name and at least one entry in the main list or a variant; not when
    nothing changed.
  - `std::vector<journal::Record> to_records(const RoutineDraft&, std::span<const exercises::Exercise> current,
    const Rotation& rotation, journal::RecordTime now)`:
    the routine (empty variants dropped, `variant_position` −1 when none are left), every draft exercise that differs
    from the state's version, and — on delete — the hidden routine plus a rotation record without it. Records are
    encoded with 3b's codecs (so `other_keys` and the routine's `note` survive) and stamped by `TrainingStore::save`
    (R9 bump).
- GLOSSARY: "Draft" (an editor's unsaved copy of a routine and the exercises it changed; written on SAVE only).

Ruling: an empty variant is dropped on save, so emptying a variant removes it (open owner question: removing a
variant) — cost if wrong: a REMOVE VARIANT button.
Ruling: DELETE EXERCISE (E16) hides the exercise everywhere and removes it from the routine being edited; other routines
keep their entry, and sessions and editors skip hidden exercises — cost if wrong: one pass over every routine.
Ruling: exercise edits made from a routine's editor are saved with that routine's SAVE (DESIGN-LANGUAGE: one save point
per page, "the routine, not each exercise") — cost if wrong: a SAVE on the exercise page.

- [ ] **Step 1: Failing tests:** `start_and_save_unchanged_writes_nothing`; `rename_marks_dirty`;
  `move_variant_block_as_one_item` (Routine B: moving the block up puts it after Deadlifts); `move_clamps_at_ends`;
  `limits` (sets 10 + 1 = 10, reps 0 → 1, rest 600 + 15 = 600, rest steps of 15); `empty_variant_is_dropped`;
  `new_exercise_is_saved_with_the_routine` (two records, one append's worth); `secondary_never_holds_primary`;
  `delete_routine_hides_it_and_drops_it_from_the_rotation`; `delete_exercise_hides_it` (a hidden exercise record and
  no set record among the output); `can_save` cases.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat: the routine draft`.

### Task 6: The routine editor

**Files:**
- Create: `components/routines/include/routines/ui/{routine_edit_view,routine_edit_page}.h` (the view header pure),
  `components/routines/src/ui/{routine_edit_page,add_exercise_layer}.cpp`,
  `components/app/include/app/ui/routine_edit_view_copy.h`,
  `components/app/src/ui/{routine_edit_view_copy,routine_edit_controller}.cpp`, `…/routine_edit_controller.h`
- Modify: `components/ui_kit/include/ui_kit/widgets.h`, `components/ui_kit/include/ui_kit/icons.h` + the icon fonts
  (`arrow_upward`, `arrow_downward` for reorder, `swap_vert` for the variant block row; `tools/make_fonts.sh`),
  `components/app/src/ui/routines_controller.cpp`, `components/copy/include/copy/copy_table.inc`,
  `sim/scenarios/sim_scenarios_routines.cpp`
- Test: `tests/host/app/routine_edit_view_copy_test.cpp`

**Interfaces:**
- Consumes: `RoutineDraft` and its edits, `TrainingStore::save`, `open_layer`, `open_confirm`, `make_muscle_icon`.
- Consumes also: Task 2's `ui_kit::open_text_entry_page`.
- Produces:
  - `RoutineEditView` (rows of the three sections, the header's dirty and error state, reorder mode, callbacks) and
    `make_routine_edit_view(const RoutineDraft&, const TrainingState&, bool is_reordering, int32_t next_variant)`.
  - Page (RoutineEdit.dc.html): `make_page` without a title (`‹ ROUTINES`, the Keyboard header) and the SAVE group
    (Global Constraints; SAVE `filled`, disabled unless `can_save`; `Unsaved changes` beside it while dirty); the scroll column
    (sections 24 apart): ROUTINE (Name ›, Type ›); EXERCISES with `REORDER` (plain, pressed look while on): rows icon
    24 px, name `item`, `3 × 8` dim, › (a tap → the exercise editor, Task 7), the variant block row (a two-way glyph,
    `Variant`, `B1 or B2`, not tappable); in reorder mode rows show ↑ ↓ (`Size::control`, the ends `off`), the last
    moved name in `Tone::accent`; ↑ ↓ are the `arrow_upward` / `arrow_downward` icons (the text fonts have no arrows); `ADD EXERCISE`; VARIANTS: per variant a 56 px row (tag `item`, `NEXT` accent for the
    next one, `ADD TO B1` plain) and its rows; `ADD VARIANT`; `DELETE ROUTINE` (plain, dim; not on a new routine).
  - Layers: Type (quick choice: the six built-in types and any other type a routine uses); ADD EXERCISE
    (RoutineEditAdd.dc.html: `NEW EXERCISE` first in `Tone::accent`, then every visible exercise A–Z with a 22 px icon, those
    already in this routine dim with `IN B`; a tap adds and closes; × adds nothing). NEW EXERCISE → the text entry
    page for its name, then the exercise editor.
  - Back with a dirty draft → confirm `Discard changes?` / `DISCARD`; SAVE → `save(to_records(…))`: ok → ROUTINES;
    error → `save_failed` line, the page stays. DELETE ROUTINE → confirm `Delete <name>? Its sessions stay in your
    history.` / `DELETE` → saved at once.
- Copy: `routine_section` "Routine", `type_row` "Type", `exercises_section` "Exercises", `reorder` "Reorder",
  `sets_reps` "{0} × {1}", `variant_row` "Variant", `variant_choice` "{0} or {1}", `add_exercise` "Add exercise",
  `variants_section` "Variants", `add_to` "Add to {0}", `add_variant` "Add variant", `delete_routine` "Delete
  routine", `delete_routine_question` "Delete {0}? Its sessions stay in your history.", `new_exercise` "New exercise",
  `in_routine_tag` "In {0}", `new_routine` "New routine"; the back label reuses the ROUTINES tab's copy row.

- [ ] **Step 1: Failing tests:** `routine_edit_view_copy_test` (Routine B rows and values as the mockup, `B1 or B2`,
  `ADD TO B1`, `NEXT` on the next variant; reorder mode: first row's ↑ and last row's ↓ disabled). Sim scenarios
  (each in both modes): `routine_edit` (from ROUTINES' Routine B row; header back and SAVE disabled, rows at x 20,
  values right at 459); `routine_edit.bottom` (scrolled: VARIANTS, ADD VARIANT, DELETE ROUTINE); `routine_edit.order`
  (REORDER on; move Reverse raises up: its name in `accent_text`, `Unsaved changes` shows, SAVE enabled);
  `routine_edit.add` (the layer: NEW EXERCISE first, `IN B` on Deadlifts, tap Bench press → a new row, layer closed);
  `routine_edit.discard` (change, back → the confirm; CANCEL keeps the change; DISCARD → ROUTINES, the journal
  unchanged); `routine_edit.save` (SAVE → ROUTINES, one append); `routine_edit.save_failed` (`is_journal_full`: SAVE
  → `Not saved. Try again`, the change still shown); `routine_edit.new` (ADD ROUTINE → the name entry page, type
  `Arms`, DONE → the editor titled Arms, SAVE disabled until an exercise is added).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots next to `RoutineEdit.dc.html` (states
  top, bottom, order, add) and `RoutineEditAdd.dc.html`.
- [ ] **Step 5: Commit** `feat: the routine editor`.

### Task 7: The exercise editor

**Files:**
- Create: `components/exercises/include/exercises/ui/{exercise_edit_view,exercise_edit_page}.h` (the view header pure),
  `components/exercises/src/ui/exercise_edit_page.cpp`, `components/app/include/app/ui/exercise_edit_view_copy.h`,
  `components/app/src/ui/{exercise_edit_view_copy,exercise_edit_controller}.cpp`, `…/exercise_edit_controller.h`
- Modify: `components/app/src/ui/routine_edit_controller.cpp`, `components/copy/include/copy/copy_table.inc`,
  `sim/scenarios/sim_scenarios_routines.cpp`
- Test: `tests/host/app/exercise_edit_view_copy_test.cpp`

**Interfaces:**
- Consumes: `RoutineDraft` edits (`set_sets/reps/rest`, `edit_exercise`, `remove_entry`, `hide_exercise`),
  `open_text_entry_page`, `open_layer`, `open_confirm`, `make_stepper` (wide), `make_muscle_icon`.
- Produces: the page (ExerciseEdit.dc.html), working on the routine editor's draft (no SAVE of its own; back returns
  to the routine editor, which shows `Unsaved changes`): `make_page` without a title, back label the routine's name
(Role::button upper-cases it; a long name is cut); the title row (name
  `title`, the muscle icon `both` 48 px at the right); `IN <ROUTINE NAME>`: Sets, Reps, Rest (`1:30`, 15 s steps)
  wide steppers; `IN EVERY ROUTINE`: Name › (text entry, 1–40 bytes), Equipment › (layer: Dumbbell, Barbell,
  Bodyweight, Machine; stored as the keys `dumbbell` …), Handle › (dumbbell only; layer: `Default handle` then each
  handle; sets the device's `handle_id`), Primary group › (layer:
  12 groups, each with its 22 px icon), Note › (multi-line text entry, 0–160 bytes; the value one line cut with
  `…`); SECONDARY GROUPS: 11 toggles (every group but the primary) in a 4-column grid, 44 px, pressed =
  `accent_fill` + `accent` outline + `accent_text`; `REMOVE FROM <ROUTINE NAME>` (plain); `DELETE EXERCISE` (plain,
  dim) → confirm `Delete <name>? Its logged sets stay in your history.` / `DELETE` → `hide_exercise`, back to the
  routine editor.
- Copy: `in_routine` "In {0}", `in_every_routine` "In every routine", `sets_row` "Sets", `reps_row` "Reps", `rest_row`
  "Rest", `equipment_row` "Equipment", `equipment_dumbbell` "Dumbbell", `equipment_barbell` "Barbell",
  `equipment_bodyweight` "Bodyweight", `equipment_machine` "Machine", `default_handle`
  "Default handle", (the Handle row reuses 3b's `handle`) `primary_group` "Primary group", `note_row` "Note",
  `secondary_groups` "Secondary groups",
  `remove_from` "Remove from {0}", `delete_exercise` "Delete exercise", `delete_exercise_question` "Delete {0}? Its
  logged sets stay in your history.", `exercise_name` "Exercise name", `routine_name` "Routine name".

Ruling: the exercise picture is not editable on the device (the web app uploads it, E15) and the page has no picture
row (the mockup has none) — cost if wrong: a look-only row.

- [ ] **Step 1: Failing tests:** `exercise_edit_view_copy_test` (Shoulder press in Routine B: `3`, `10`, `1:30`,
  Equipment `Dumbbell`, Handle `Dumbbell handle`, Primary `Shoulders`, the note cut; toggles: Triceps pressed, no
  Shoulders toggle; a bodyweight exercise has no Handle row). Sim: `exercise_edit` (rows at x 20, steppers on one
  column); `exercise_edit.bottom`; `exercise_edit.primary` (pick Chest: the title icon changes, the Chest toggle
  gone, Shoulders toggle back); `exercise_edit.note` (the note page: 3-line field above the pinned keyboard, nothing
  overlaps it); `exercise_edit.delete` (confirm → the routine editor without the row, `Unsaved changes`; SAVE → the
  exercise hidden, its sets still in the store).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots next to `ExerciseEdit.dc.html` and
  `Keyboard.dc.html`.
- [ ] **Step 5: Commit** `feat: the exercise editor, own exercises`.

### Task 8: Stats (pure)

**Files:**
- Create: `components/history/include/history/model/stats.h`, `src/model/stats.cpp`
- Modify: `docs/GLOSSARY.md` (only if a new term is needed)
- Test: `tests/host/history/stats_test.cpp`

**Interfaces:**
- Consumes: `TrainingState`, `get_session_day`, `calendar` days.
- Produces (STATS-AUDIT "Assumed stats views", approved):
  - `enum class StatsRange { weeks_4, weeks_12, year_1, all };`
    `struct RangeDays { int32_t first_day; int32_t last_day; };` `RangeDays get_range_days(StatsRange,
    calendar::Date today, int32_t first_training_day)`: as the server's R21 — whole Monday weeks ending with the
    current week: 4W / 12W / 1Y = the 4 / 12 / 52 weeks ending with this one (from that Monday to today); ALL = from
    the Monday of the first training day's week, at most 520 weeks.
  - `struct TopSetPoint { int32_t day; int32_t weight_g; int32_t reps; bool is_best; };`
    `struct ExerciseStats { int32_t session_count = 0; std::optional<TopSetPoint> top; std::optional<int32_t>
    change_g; std::vector<TopSetPoint> points; };`
    `ExerciseStats get_exercise_stats(const TrainingState&, const journal::RecordId& exercise_id, StatsRange,
    calendar::Date today)`: one point per counted session (3b's `is_session_counted`) that has a counted set of the
    exercise (its heaviest set, a tie → more reps, then the earlier), by the session's `day`, sessions ordered as the
    server's R46 (`day`, the smallest `logged_at_ms` of its sets of the exercise, session id); more than 100 sessions
    in the range → one point per calendar month (`day` = its first day, the month's top set, `is_best` if any
    session in it was), as R21; `is_best` = heavier than every earlier point in the whole history (the first
    ever point is not a best); `top` = the heaviest point in range (tie → more reps, then later); `change_g` = last −
    first point in range, only with ≥ 2 points.
  - `struct GroupStats { exercises::MuscleGroup group; int32_t last_main; int32_t last_helping; int32_t
    average_main_x10; };` `std::vector<GroupStats> get_muscle_stats(const TrainingState&, StatsRange, calendar::Date
    today)`: 12 rows in E4 order; "last" = the last complete week (Monday–Sunday before this week); main = counted
    sets whose exercise's primary is the group, helping = whose secondary holds it; the average = main sets per
    complete week in the range (4W: the 4 complete weeks before this one; 12W: 12; 1Y: 52; ALL: every complete week
    since the first training day), × 10 rounded.
  - `std::vector<journal::RecordId> get_stats_exercises(const TrainingState&, const routines::Routine* next_routine,
    int32_t next_variant)`: exercises with a counted set, the next routine's items first (the controller passes the
    suggestion's routine: `history` sits below `suggestion`), then by name. Hidden exercises with sets are included.

- [ ] **Step 1: Failing tests:** `top_set_per_session` (two sets 55 × 10 and 57.5 × 6 → 57.5 × 6);
  `bests_over_all_history` (a best before the range still counts: a later equal weight is no best);
  `change_needs_two_points`;
  `range_cuts_by_week` (4W excludes a session on Sunday 2026-11-29, includes Monday 2026-11-30); `points_by_date_keep_gaps` (days 2 and 9 and 58);
  `muscle_last_week_and_average` (the Stats mockup's data shape: back main 6, helping 3 in the last week; a part
  week this week is ignored); `hidden_exercise_still_counts`; `hidden_set_never_counts`;
  `hidden_session_counts_again_after_a_later_set` (R22); `range_is_whole_weeks` (4W on Thursday 2026-12-24 starts
  Monday 2026-11-30); `empty_range` (no points, no top, no change); `all_with_150_sessions` → monthly points in
  order, bests kept.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat: stats from the device's own journal`.

### Task 9: STATS

**Files:**
- Create: `components/history/include/history/ui/{stats_view,stats_screen}.h` (the view header pure),
  `components/history/src/ui/{stats_screen,stats_view_copy}.cpp`, `components/ui_kit/src/ui/{point_chart,group_bar}.cpp`,
  `components/app/src/ui/stats_controller.{h,cpp}`, `sim/scenarios/sim_scenarios_stats.cpp`
- Modify: `components/ui_kit/include/ui_kit/{widgets,widget_specs}.h`, `components/app/src/ui/app_controller.cpp`,
  `components/copy/include/copy/copy_table.inc`
- Test: `tests/host/history/stats_view_copy_test.cpp`

**Interfaces:**
- Consumes: Task 8, `make_segmented`, `open_layer`, `exercises::get_group_rgb`.
- Produces:
  - In `widget_specs.h` (pure; no `point_chart_spec.h`): `struct ChartPoint { int32_t x_day; int32_t y; std::string label; bool is_marked; };`
    `struct ChartAxisLabel { int32_t value; std::string text; };` `struct PointChartSpec { int32_t first_day;
    int32_t last_day; int32_t y_min; int32_t y_max; std::vector<ChartPoint> points; std::vector<ChartAxisLabel>
    y_labels; std::vector<ChartAxisLabel> x_labels; bool shows_point_labels; };`
    In `widgets.h`: `lv_obj_t* ui_kit::make_point_chart(lv_obj_t* parent, const PointChartSpec&)` (Stats.dc.html: y labels in a
    26 px column, grid lines `off`, the line through the points in dim 1.5 px, points 8 px circles — open
    (`background` fill, text outline) or marked (`accent`), each label 22 px above its point (`label` role; dim,
    marked in `accent_text`), x labels at the bottom; x by day, so gaps show; drawn in `LV_EVENT_DRAW_MAIN`).
  - `struct GroupBarSpec { int32_t main_permille; int32_t helping_permille; int32_t average_permille; uint32_t
    main_rgb; uint32_t helping_rgb; };` (in `widget_specs.h`) `lv_obj_t* ui_kit::make_group_bar(lv_obj_t* parent, const GroupBarSpec&)`
    (10 px tall bar, main then helping, the average a 2 × 16 dim mark).
  - `StatsView` and `make_stats_view(…)` (`stats_view_copy.cpp`): exercise view — the exercise name, SESSIONS,
    TOP SET (`60 kg × 8`), CHANGE (`+7.5 kg`, `Tone::accent` when > 0; `–` without two points), the chart (y: three
    lines at round kg values spanning the points; x labels: the month starts in range, `label`; point labels = reps,
    only when ≤ 16 points), the legend `REPS ABOVE EACH SET` (only with point labels) and `NEW BEST`; empty range →
    `no_sets_in_range`; nothing logged at all → `stats_empty`. Muscles view — the header row (SETS, MAIN / HELPING
    legend, LAST, AVG) and 12 rows (name `body`, dim when last main is 0; the bar on a scale of max(12, the largest
    value); LAST; AVG with one decimal, `.0` dropped).
  - Screen (Stats.dc.html): `EXERCISE | MUSCLES` left and `4W | 12W | 1Y | ALL` right on one 42 px row (a new `Size`
    entry); the exercise
    view adds a 48 px picker row (name `item`, ›) → a layer of `get_stats_exercises` names; choices remembered in NVS
    `app` (`stats_view`, `stats_range`, `stats_ex`).
- Copy: `stats_exercise` "Exercise", `stats_muscles` "Muscles", `range_4w` "4W", `range_12w` "12W", `range_1y` "1Y",
  `range_all` "All", `sessions` "Sessions", `top_set` "Top set", `change` "Change", `kg_change` "{0} kg",
  `reps_above` "Reps above each set", `new_best` "New best", `sets_header` "Sets", `main` "Main", `helping`
  "Helping", `last` "Last", `avg` "Avg", `no_sets_in_range` "No sets of this exercise in this range",
  `stats_empty` "Log a session to see stats here", `choose_exercise` "Exercise".

Ruling: the chart is a ui_kit custom-drawn widget, not `lv_chart` (the design spec said "LVGL's chart widget") — why:
points sit by date with a label each, which `lv_chart`'s evenly spaced series can't do (STATS-AUDIT finding 3) — cost
if wrong: none; the spec's wording only.
Ruling: ranges, bests, session order and the month buckets follow the server's R21/R22/R46 rather than "the last N
days" — why: the web app (Y11) shows the server's numbers and the two must agree — cost if wrong: one function,
`get_range_days`.
Ruling: the device computes the graphs from its own journal now; H1a's server-computed points arrive with plan 4 and
may replace these when the device's journal no longer holds the whole history — cost if wrong: two sources to
reconcile in plan 4.
Ruling: the exercise picker is a 48 px row under the switches (the audit names a picker; the mockup draws none) —
cost if wrong: 48 px of chart height (the chart keeps ~190 px).

- [ ] **Step 1: Failing tests:** `stats_view_copy_test` (Deadlifts 12W from a fixture shaped like the mockup's: `11`,
  `60 kg × 8`, `+7.5 kg`, three y labels 50 55 60, month labels OCT NOV DEC; 17 points → no point labels and no
  reps legend; muscles: `Abs / core` row, AVG `5.5`, `3`). Sim: `stats` (12W exercise view: the chart's points
  inside its box, labels not overlapping, everything above the tab bar), `stats.muscles` (12 rows of 24 px, bars on
  one left edge, LAST and AVG right-aligned), `stats.empty` (History::none: `stats_empty`), `stats.all` (150
  sessions of demo data: draws monthly points, no point labels), `stats.remembers` (pick MUSCLES and 1Y, leave and come back: the
  same).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots next to `Stats.dc.html` (view
  exercise and muscles).
- [ ] **Step 5: Commit** `feat: STATS`.

### Task 10: The media port, MUSIC and the session's media bar

**Files:**
- Create: `components/media/{CMakeLists.txt,include/media/model/media_state.h,include/media/port/media_source.h,
  include/media/service/no_media_source.h,src/service/no_media_source.cpp,include/media/ui/{media_view,music_screen}.h,
  src/ui/{music_screen,media_bar,media_view_copy}.cpp}` (`media_view.h` pure), `components/demo/include/demo/demo_media_source.h`,
  `components/demo/src/service/demo_media_source.cpp`, `components/ui_kit/src/ui/{play_ring,volume_bar}.cpp`,
  `components/app/src/ui/music_controller.{h,cpp}`, `sim/scenarios/sim_scenarios_music.cpp`
- Modify: `components/app/include/app/app.h` (`AppPorts::media`), `components/app/src/ui/{app_controller,
  session_controller}.cpp`, `components/session/src/ui/session_screen.cpp` (the media bar in its slot),
  `main/app_main.cpp`, `sim/sim_app.{h,cpp}`, `components/ui_kit/include/ui_kit/widgets.h`,
  `components/ui_kit/include/ui_kit/icons.h` + the icon fonts (`play_arrow`, `pause`, `skip_previous`, `skip_next`;
  `tools/make_fonts.sh`),
  `components/copy/include/copy/copy_table.inc`, `docs/GLOSSARY.md`
- Test: `tests/host/media/media_view_copy_test.cpp`, `tests/host/demo/demo_media_source_test.cpp`

**Interfaces:**
- Produces:
  - `struct MediaState { bool is_available = false; std::string title; std::string artist; bool is_playing = false;
    int32_t position_s = 0; int32_t duration_s = 0; int32_t volume_pct = 0; };`
    `class MediaSource { public: virtual ~MediaSource() = default; virtual MediaState get_state() const = 0; virtual
    void play_pause() = 0; virtual void next() = 0; virtual void previous() = 0; virtual void set_volume(int32_t pct)
    = 0; std::function<void()> on_changed; };` `media::NoMediaSource` (never available; the device's until plan 6).
  - `demo::DemoMediaSource(shared::Scheduler&)`: "Midnight City", "M83", 134 of 243 s, 45 %, playing; the position
    moves each second while playing; next/previous change the title from a list of three.
  - ui_kit: `lv_obj_t* make_play_ring(lv_obj_t* parent, int32_t size_px, bool has_ticks)` +
    `update_play_ring(obj, int32_t position_permille, bool is_playing, bool is_enabled)` (DESIGN-LANGUAGE "Media
    controls": 104 px with a ring of ticks lit to the position on MUSIC; 40 px plain 2 px ring on the media bar; inside
    an `accent_fill` disc with an `accent` outline and the `play_arrow` / `pause` icon); `lv_obj_t* make_volume_bar(lv_obj_t*
    parent, std::function<void(int32_t pct)> on_change)` + `update_volume_bar(obj, int32_t pct, bool is_enabled)` (24
    rising segments 6..29 px tall, 3 px gaps, lit = text colour, others `off`; a tap or drag sets the value).
  - `MediaView` + `make_media_view(const MediaState&)`: times `02:14` / `04:03`, `PLAYING` (`Tone::accent`) / `PAUSED`
    (dim), `45 %`; unavailable → `music_not_set_up`, controls disabled.
  - MUSIC tab (Music.dc.html): the status line (four level bars + the word), title (`title`), artist (`body`), the
    ring row (position time, previous glyph, the 104 px ring, next glyph, duration time), VOLUME and the bar with
    `45 %`; the TRIGGERS section is left out until plan 6.
  - The session screen's media bar (SessionSet.dc.html's bottom 56 px): previous (40 × 48), the 40 px ring, next,
    title and artist (`body`, two lines, cut with `…`); unavailable → the controls disabled and `music_not_set_up`
    dim; the workout-music button is left out until plan 6.
- Copy: `playing` "Playing", `paused` "Paused", `volume` "Volume", `percent` "{0} %", `music_not_set_up` "Music
  controls come with Home Assistant".
- GLOSSARY: "Media bar" (the session screen's bottom bar: previous, play/pause, next, the song).

Ruling: MUSIC and the media bar are shells over `MediaSource`; on the device `NoMediaSource` until plan 6 connects Home
Assistant's media player (the spec's `media` slice is M's `player`, which needs the `home_assistant` slice) — cost if
wrong: none, plan 6 adds a provider.

- [ ] **Step 1: Failing tests:** `media_view_copy_test` (times, states, the unavailable text);
  `demo_media_source_test` (the position moves only while playing; volume clamps 0..100). Sim: `music` (demo:
  PLAYING, the ring's lit ticks ≈ 55 %, volume 11 of 24 segments lit), `music.paused`, `music.unavailable`
  (`NoMediaSource`: the not-set-up line, controls in `off`), `session.media` (the bar shows `Midnight City` / `M83`;
  a tap on play/pause flips the demo source), `session.media_unavailable`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests, both shot runs → 0 failed; look at the shots next to `Music.dc.html` and
  `SessionSet.dc.html`'s bottom bar.
- [ ] **Step 5: Commit** `feat: MUSIC and the session's media bar over a media port`.

### Task 11: The plan 3a carry-overs (keyboard case, fonts, sim checks)

From `docs/RESUME.md` "Carry into plan 3b / 3c" (the Wi-Fi ones are in Task 3; 3b took the copy rows, the time_text
helpers, the filled button's pressed look and `place_in_bar`). Last before the board, so every screen of 3b and 3c is
checked again after the font changes.

**Files:**
- Modify: `components/ui_kit/src/ui/keyboard.cpp`, `tools/fix_font_metrics.py`, `tools/make_fonts.sh`, the regenerated
  `components/ui_kit/src/ui/fonts/*.c`, `components/ui_kit/include/ui_kit/type_tokens.h` (only if the icon line
  heights move there), `sim/scenarios/{sim_scenarios_setup,sim_scenarios_start_up,sim_scenarios_app}.cpp`,
  `components/ui_kit/src/ui/text_line.cpp` (the layout tag of a span group), `docs/RESUME.md` (strike the carried
  items)

**Interfaces:** none new.
- The keyboard's own words (`123`, `#+=`, `ABC`, the space word, the return word) are upper-cased through the same
  path every `Role::button` text takes (`internal::shown_text(role, text)`, `ui_kit/src/ui/roles.cpp`), not by the
  keyboard's own upper-casing.
- Fonts: the `title` clip range in `fix_font_metrics.py` set to the measured value (read the script's own measurement
  output); the icon fonts' line height made equal to `type_tokens.h`'s (22/20/16 — change whichever side is wrong,
  so an icon centres on its text); Saira is instanced once per weight (500 and 300 each from one instance, not two).
  Run `tools/make_fonts.sh`; report each font's bytes before and after.
- Sim checks: the disabled-keyboard check gets a positive control (the same check passes on an enabled keyboard and
  fails on a disabled one); the `non_latin` shot shows the placeholder glyph; `check_names_as_given` is called in
  `5ghz.back`, `unusable.retry` and `offline`; the boot checks measure the shown version string (from
  `boot_heading_text()`), not the literal "1.2.3"; one copy of the pixel helpers in `sim_scenarios_app.cpp`
  (shared from `sim_layout_check`); the layout system's §8 tag of a `text_line` span group names each span's own role,
not only the tallest (`text_line.cpp`; the spec `docs/superpowers/specs/2026-12-03-layout-system.md` §8).

Ruling: these land in one task at the end of 3c, not spread over feature tasks — why: the font changes move glyph
boxes on every screen, and doing them once, last, means one re-check of every shot — cost if wrong: none.

- [ ] **Step 1:** Make each sim check change first and see it fail where it should (the positive control: run it
  once against an enabled keyboard and once against a disabled one).
- [ ] **Step 2: Implement**; run `tools/make_fonts.sh`.
- [ ] **Step 3: Run** host tests, `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; `firmware/tools/sim.sh walk
  setup.join` → ok; look at the HOME, session, settings and setup shots for moved text.
- [ ] **Step 4: Commit** `fix: plan 3a carry-overs: keyboard case, fonts, sim checks`.

### Task 12: On the board, and the docs

**Files:**
- Create: `docs/features/{routines,stats,settings,music}.md`
- Modify: `ARCHITECTURE.md`, `docs/DEVELOPMENT.md` (scenarios), `docs/RESUME.md`, touched slices' `README.md`

- [ ] **Step 1: Run** host tests and both shot runs → 0 failed; `firmware/tools/device.sh build` → ok, report the app
  partition's free %.
- [ ] **Step 2:** Commit first. On the board (direct, only `/dev/cu.usbserial-16`; gone → stop and report):
  `device.sh flash`, `device.sh monitor 60` → the boot heading, `journal: ok, <n> records` (the owner's sets from 3b
  still there), `app: home`, no crash, no network name. No serial taps, no edits: the journal is the owner's.
- [ ] **Step 3:** Docs: the four feature docs; ARCHITECTURE's component table (`settings`, `media`, `routines`,
  `history` screens); RESUME ("owner look: every tab vs the mockups; try the editors, the theme, STATS after a few
  sessions").
- [ ] **Step 4: Commit** `docs: firmware screens on the board`.
