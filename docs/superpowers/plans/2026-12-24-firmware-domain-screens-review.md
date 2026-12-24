# Review of plans 3b and 3c (2026-12-24)

Plans: `2026-12-24-firmware-domain.md` (3b) and `2026-12-24-firmware-screens.md` (3c), checked against `main` after
plan 3a (ui_kit API), `docs/RESUME.md`, and plan 2's Contract (`/Users/caw/git/esp32-workout-server/protocol/README.md`,
`seed.json`, `fixtures/`). Both plans were edited in place; each decision is recorded in the plan as a "Ruling".

Totals: **3b** 8 blockers, 9 important, 8 minor (24 fixed, 1 skipped). **3c** 2 blockers, 6 important, 5 minor (all
13 fixed). Plus the RESUME carry-overs, placed in tasks.

## Plan 3b

| # | Finding | Severity | Fix |
| --- | --- | --- | --- |
| 1 | The record envelope and data keys differed from the Contract: `changed_at` in seconds, `approximate`, kind `chip`, `short_name`/`dumbbell_count`/`entries`/`variant_position`/0-based `variant`/`set_number`/`logged_at`, no session `day`, group `abs`. | blocker | Global Constraints and Tasks 1, 3, 4 now use the Contract: `changed_at_ms` and every time in ms, `approx`, `weight_chip`, `short`, `dumbbells`, `items` with the block item, 1-based `variant`, `set_no`, `logged_at_ms`, `day` on every session (server stats drop sessions without it), `core`. The C++ structs keep their own names; a mapping line says which key each one becomes. Controller's ruling added in Task 3. |
| 2 | The seed table contradicted `seed.json` (equipment, names, `core`, weight 0, `short` null, type `full_body`, notes), the "CORRECTED" note left two slug sets, and `seed-ids.json` never existed. | blocker | The seeds are now `seed.json` verbatim (`make_seed_records.py` → `seed_records.inc`), with no content restated. The handle and the two chips also come from `seed.json`: the controller said plan 2 adds `handle/default`, `chip/2.5`, `chip/0.5` and re-applies the seed on every start. The script stops if they are missing. Plan 2 must be merged before 3b starts. |
| 3 | `*_copy.cpp` files are built by the host tests without LVGL, yet the view headers they include would have pulled in LVGL: `MarkTone` and `DumbbellSpec` were in `widgets.h`, `fill_*`/`open_*` were in the view headers, and the "pure" `vector_drawing.h` declared `make_vector_drawing(lv_obj_t*)`. | blocker | New Global Constraint: view headers are pure, widget specs go in the pure `ui_kit/widget_specs.h`, and LVGL functions go in `*_screen.h`. Tasks 7–11 changed to match. |
| 4 | An append that failed half-way left a partial line. The next good append was written after it on the same line, so a set the screen had confirmed would fail its CRC at the next start (P1). | blocker | Task 1: the journal tracks each file's length and cuts a failed append back. If that cut fails too, the journal turns read-only for the rest of the run. Tests `failed_write_cuts_its_bytes` and `failed_cut_turns_read_only`; Review Focus 1. |
| 5 | Clock not set: the floor (newest record) was read again on every call, so each record added the uptime again. Gaps between sets grew past 2 h, sessions split and the rest timer broke. | blocker | Task 4/6: the floor is fixed once per run (ruling); test `record_time_is_steady_within_a_run`; Review Focus 3. |
| 6 | The journal was opened twice: once in `app_main` (Task 2) and again in `load_training` (Task 6). | blocker | It is opened once: Task 6's `load_training` replaces Task 2's `open`. |
| 7 | `tools/` was ambiguous: the paths rule said repo root, but `device.sh` and `make_fonts.sh` live in `firmware/tools`, and the two generator steps said "repo root". | blocker | `tools/` now always means `firmware/tools/`. Both generators live there and are run from the repo root. |
| 8 | Tests read `protocol/` files, but the host tests had no path to them. | blocker | Task 1 adds `PROTOCOL_DIR` to `tests/host/CMakeLists.txt` and tests `conflicts.json` and every records fixture. |
| 9 | R9's bump was missing: an undo or a variant switch in the same ms (in the same second before this fix) tied with the version before it and lost at replay. | important | Task 4: the store stamps every write `max(now, kept + 1)`; test `undo_in_the_same_ms_wins`. |
| 10 | Double tap: the busy guard only covers the write in flight (one frame in the sim, tens of ms on the board), so a finger's double tap 150–300 ms apart logged two sets. | important | Task 10: `kLogHoldOffMs` 1 s after a saved set (ruling). The sim check now also taps twice 200 ms apart. |
| 11 | "Visible session" was undefined, and R22 (a hidden session counts again after a later set; a hidden session hides its sets) was missing. | important | Task 4 adds `is_session_counted` and `is_set_counted`, which every day, rule and stat uses. The session day comes from `day`. |
| 12 | `find_running_session` said a session with no visible sets keeps running; the undo ruling said it doesn't. | important | It does not run. Ruling reworded; test `undone_only_set_is_not_running`. |
| 13 | A device edit dropped data keys the device doesn't know, such as the seed routines' `note` and future web fields. | important | Every codec keeps those keys in `other_keys` and writes them back (ruling); round-trip tests on the fixtures. |
| 14 | The session pill was built in `app_shell` (an 8 px square, hand-centred), which `check_roles.py` forbids, and `widgets.h` says the status line has exactly two children. | important | Task 9: new `ui_kit::set_status_pill` built on `place_in_bar(BarPlace::middle)`; the `widgets.h` comment is updated. |
| 15 | The new glyphs (chevrons, minus, dumbbell, how-to) were not in the icon fonts, and Task 10 said only `font_readout` changes. | important | Global rule: Material Symbols icon in `icons.h`, then `make_fonts.sh`. Tasks 7 and 10 name their icons. |
| 16 | The plans used names that don't exist on main: a "primary" button, colour names used as text colours, a 48 px bar with no builder, and the "Pairing"/"Keyboard" headers. | important | Global mapping added (filled, the tones, `make_nav_bar`/`make_page`/`place_in_bar`). `make_nav_bar` gets a `Size bar_size` parameter (Task 7). |
| 17 | No weight step was given. The seeds now weigh 0 and the demo weights were undefined, so Task 11's "8 kg → USE 7.25" could not happen. | important | `kWeightStepG` 250 (ruling). The demo weights start at 6 kg (dumbbell), 40 kg (barbell) and 0 (bodyweight). Task 11's sim sets 8 kg with + first. |
| 18 | `bootloader_random_enable` needs `bootloader_support`. | minor | Added to the `main` REQUIRES. |
| 19 | Month files were not told apart from `meta.json.tmp` and other files. | minor | Only `YYYY-MM.jl` names are month files; test added. |
| 20 | A read-only journal (newer `v`) showed no notice on HOME. | minor | `storage_read_only` notice; the action is disabled. |
| 21 | 44 px `control` buttons broke `widgets.h`'s 48 px touch rule. | minor | Drawn at 44, touched over 48 (extended click area); comment updated (ruling). |
| 22 | The `home` copy row duplicated `tab_home`. | minor | Reuses `tab_home`. |
| 23 | Unknown kinds (plan 6's `trigger`) would be counted as damaged lines. | minor | `RecordKind::other` is kept and the store ignores it. |
| 24 | The journal's CMakeLists did not say the host tests and sim skip `src/adapter`. | minor | It now returns early when not `ESP_PLATFORM`, as `logbook`'s does. |
| 25 | `ReadOnlyKvStore` duplicates `HeldKvStore`'s write hold. | minor | Skipped: small, and it works. |

## Plan 3c

| # | Finding | Severity | Fix |
| --- | --- | --- | --- |
| 1 | `COPY(delete, …)` becomes `CopyId::delete`, a C++ keyword, so it doesn't compile. | blocker | Renamed `delete_action`. |
| 2 | The view headers (settings, stats, media, editors) declared LVGL functions, and `point_chart_spec.h` was a separate header; the `*_copy.cpp` files wouldn't build in the host tests. | blocker | 3b's pure-header rule now applies here too: specs go in `widget_specs.h`, LVGL functions in `*_page.h`/`*_screen.h`. |
| 3 | SAVE and "Unsaved changes" in a header had no ui_kit API, and hand placement in a slice is forbidden. | important | Global Constraint: a `ui_kit::line` pinned with `place_in_bar(BarPlace::end)` (the second use of that 3a carry-over). |
| 4 | Stats ranges were "the last N days", unlike the server (whole Monday weeks, R21); there was no month bucket over 100 sessions, and no R22/R46 order. | important | Task 8 follows the server (ruling); tests `range_is_whole_weeks` and the R22 case. Review Focus 3 updated. |
| 5 | The new glyphs (↑ ↓, the two-way glyph, play/pause/next/previous) are missing from the fonts; the text fonts have no arrows. | important | Tasks 6 and 10 add the icons and run `make_fonts.sh`. |
| 6 | Nothing said what happens when a Settings stepper's write fails (`busy`, `storage_full`). | important | `busy` tries again after 1.5 s; any other failure puts the stored values back and shows `save_failed`. |
| 7 | A routine's `type` is stored as a key (`full_body`), or other text such as `strength`; ROUTINES would have shown the raw key. `never_done` also duplicated the existing `never` row. | important | Task 4 shows the key's copy row, or other text as given, and uses `never`; Task 5 adds `set_type`. |
| 8 | The theme must be applied before the boot screen, which `app_main` shows before `Device` (with its NVS store) exists. | important | Task 1 reads the theme with a short-lived `NvsKvStore{"app"}` before `show_boot_screen()`. |
| 9 | `sim::AppStart` could not restart on the same memory stores, which `theme_persists` needs. | minor | `keeps_stores` added. |
| 10 | `forget_network` would duplicate the existing `erase_saved_network`, and `on_link_changed` has only one slot. | minor | Uses `erase_saved_network`; the Wi-Fi page's controller chains the callback and restores it when it closes. |
| 11 | The scroll thumb at x 470 conflicts with `set_content_scrolls` (no thumb). | minor | The tab uses a `make_scroll_column`-style list. |
| 12 | The text entry page didn't say which 3a parts to build it from. | minor | Named: `make_page`, `make_text_field`, `make_keyboard`, `pin_keyboard`, `ReturnKey.is_ready`. |
| 13 | The 42 px stats switch row has no `Size` entry. | minor | Noted: a new `Size` entry. |

## RESUME carry-overs placed

- 3b Task 9 deletes the 12 unused copy rows; `never` stays because 3c uses it.
- 3b Task 9: the session pill is the first use of `place_in_bar`; 3c's SAVE group is the second.
- 3b Task 10 removes the lunar and pause-date helpers from `time_text`.
- 3b Task 7 decides the filled button's pressed look: an `accent` fill with `background` words. RESUME listed it under 3c; it moved here because LOG SET is the first filled button tapped over and over.
- 3c Task 3 takes the Wi-Fi items: the `is_wpa_password` multibyte test, the Joining… row found by network name, and `-Wmissing-field-initializers`.
- New 3c Task 11 takes the rest: the keyboard upper-casing its own words outside `shown_text`, the three font items, and the six sim-check items. The board task is renumbered to Task 12.
