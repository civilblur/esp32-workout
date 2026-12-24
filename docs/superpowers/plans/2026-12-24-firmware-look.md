# Firmware look (plan 3a) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The board and the simulator look like the device mockups: SIBYL's palette (dark and light), the Saira type
scale, outline widgets with square corners, the 32 px status bar, the 56 px header and tab bar with the accent mark,
and the Wi-Fi setup pages built from the mockups' parts, with the setup fixes from the UX review (a refused password
goes back to the password page, TRY AGAIN on the can't-join page); the commute code copied in plan 1 that nothing
uses is gone.

**Architecture:** Restyle `firmware/components/ui_kit` in place: tokens (palette, metrics), fonts (static Saira
instances made by `tools/make_fonts.sh`), roles (the type scale, upper-casing), then the widgets, the keyboard, the
bars and the setup pages. Remove dead commute code first, so the restyle touches only what stays. The setup flow
change is made in the pure `app/model/setup_flow` first (host tests), then wired in `SetupController`. No new app
screens: HOME and the other tabs stay empty (plan 3b).

**Tech Stack:** ESP-IDF 5.5.1, C++23, LVGL 9.2.2, `lv_font_conv@1.5.3` + fontTools, doctest host tests, SDL2 sim.

**Spec:** `docs/DESIGN-LANGUAGE.md` (all of it), the device mockups `docs/mockups/project/{Home,Settings,Routines,
Keyboard,Pairing,LightHome,LightSettings}.dc.html` (read the HTML's markup and its `c` values; never open a browser),
and the research map `docs/superpowers/plans/2026-12-24-firmware-look-map.md` (every current file:line and gap; read
it first). Where DESIGN-LANGUAGE and the mockups disagree, the mockups win (Task 2 updates DESIGN-LANGUAGE to match).
Paths below are relative to `firmware/` unless they start with `docs/`; `ui_kit/…` means `components/ui_kit/…`.

**Plan series:** 1 firmware base (done) → **3a firmware look (this)** → 3b firmware domain + screens → 2 server →
4 sync + pairing → 5 web app → 6 Home Assistant. 3a goes before 2 because the owner judges progress on the board.

## Global Constraints

- All plan 1 constraints stand (`docs/superpowers/plans/2026-12-24-firmware-base.md`, "Global Constraints"): S and M
  (`/Users/caw/git/esp32-commute-simple`, `/Users/caw/git/esp32-music-display`) read only; only port
  `/dev/cu.usbserial-16`, never `-110` or the XIAO; no eFuse; nothing logs a network name or password; every word on a
  screen from the copy table (`COPY(id, sv, zh_hk, en)`, app passes `Language::en`, new rows English in all three
  columns); pure `model/`; host tests compile only `src/{model,service}`; app must not REQUIRE board; one main loop.
  Never open a browser (CLAUDE.md).
- Owner (2026-12-24): small flash/monitor runs may call `tools/device.sh` directly on `-16`; heavy runs go through the
  test queue. Work on branch `firmware-look`; when the plan is done and reviewed, merge to `main` and push.
- Commands every task uses: `tools/test-host.sh` (host tests + `check_glyphs.py`, `check_roles.py`, `check_purity.py`),
  `tools/sim.sh shots` and `SIM_LIGHT=1 tools/sim.sh shots` (all scenarios + in-process sim checks; "0 failed"),
  `tools/device.sh build`. Run them from the repo root as `firmware/tools/…`.
- Palette (dark / light; panel has no alpha, so blends are precomputed opaque colours):
  bg `#0B1016` / `#FFFFFF`; fg `#F2F5F7` / `#0A0A0A`; dim `#9A9EA2` / `#676767`; line `#244B54` / `#80CEDF`;
  accent `#5FD4E6` / `#009DBF`; accent_text `#5FD4E6` / `#00809C`; accent_fill `#15282F` / `#E0F3F7`;
  warn `#E6B35F` / `#9A6417`; off `#3E4248` / `#C9C9C9`. No red, green or blue anywhere: errors use warn. No shadows,
  no gradients. Pressed (button, row, key, tab) = `accent_fill`.
- Type scale (Saira, wdth 100; px / line box / weight / tracking px / case):
  label 12/16/500/+2/UPPER; body 16/22/400/0; item 20/26/400/0; button 15/20/500/+2/UPPER; title 28/32/300/+1/UPPER;
  readout 44/44/300/0 tabular. Every Saira font has tabular digits (`tnum` frozen, Task 3) and keeps its kerning.
  Upper-casing is done on screen by the role (`label`, `button`, `title`) through `to_upper_latin1`; the copy table
  keeps its case. A network name is never shown in those three roles.
- Metrics: screen margin 20 (content column x 20–460); spacing steps 4, 8, 12, 16, 24, 32 only; radius 0 everywhere;
  lines 1 px; buttons 48 px tall; list rows ≥ 56 px; status bar 32 px with a 1 px line under it; header 56 px with a
  1 px line under it; tab bar 56 px; keyboard keys 52 px, gap 4, side padding 8, bottom padding 8 (keyboard 228 px
  tall); scroll thumb 2 px in `off`, 8 px from the screen's right edge. LVGL areas are inclusive: "ends at x = 460"
  means `x2 == 459`.
- Icons: Material Symbols Rounded instanced `FILL=0, wght=300, GRAD=0, opsz=20` (outline): `font_icon` 22 px
  (keyboard shift/delete), `font_icon_tab` 20 px (tab icons, header chevron), `font_icon_small` 16 px (list
  chevrons). Codepoints (from `build/fonts/MaterialSymbolsRounded.codepoints`): home `E9B2`, notes `E26C`, bar_chart
  `E26B`, music_note `E405`, tune `E429`, chevron_left `E5CB`, chevron_right `E5CC`, shift `E5F2`, backspace `E14A`.
  The Wi-Fi lock, the signal fan and the spinner are drawn, not glyphs. No `font_icon_large`.
- Sim lookups by copy text: `app::find_label_centre` / `find_key_centre` also match the upper-cased form of the text
  (Task 4), so scenarios keep calling `word(CopyId::…)` with the copy row's own case.

## Review Focus

1. A 32-character Wi-Fi name in the network list: truncated with `…` on one line, never over the lock/signal glyphs.
   (Pinned: Task 9 `setup.long_name`.)
2. A Wi-Fi name with letters Saira lacks (`Café 網`): the missing glyphs show LVGL's placeholder, no crash, the row is
   still tappable and joins. (Pinned: Task 9 `setup.non_latin`.)
3. Light palette: every frame and setup shot renders in light too (`SIM_LIGHT=1`), passes the same sim checks, and
   really uses the light colours. (Pinned: Task 2 `tokens_test`; Task 9 pixel checks in `setup` and `app`.)
4. Wrong password: the router's refusal brings back the password page with the typed text kept, the error line in
   `warn` under a `warn`-outlined field, above the keyboard, which stays pinned to the bottom with nothing over it;
   JOIN stays disabled until the password has a valid WPA length. (Pinned: Task 8 `setup_flow_test`,
   `wifi_credentials_test`; Task 9 `setup.password.wrong`, `setup.password`.)
5. Upper-casing label/button/title text: Latin-1 letters change case (`é` → `É`), `ß` and digits stay, the copy table
   text is unchanged, network names are never upper-cased. (Pinned: Task 4 `text_case_test`, `copy_test`, sim §8.)
6. A saved network at boot still goes HOME after any failed, refused or timed-out join; only the owner-picked path
   shows the password page again or the can't-join page. (Pinned: Task 8 `setup_flow_test`; Task 9 `setup.offline`.)

---

### Task 1: Remove the dead commute code

**Files:** everything in the map's §5 table marked "yes", with the touches it lists. In short:
- `ui_kit/src/ui/glance.cpp`: move `make_spinner` + `turn_spinner` into a new `ui_kit/src/ui/spinner.cpp`, and
  `add_wifi_row_icons` + `draw_lock` + `draw_fan` + `draw_fan_parts` + their constants (`glance.cpp:50-83`, `:138`,
  `:328`, `:358`) into a new `ui_kit/src/ui/wifi_icons.cpp`; then delete the rest of `glance.cpp` (`make_time_ring`,
  `make_time_bar`, `update_time_*`, `make_animated_wifi`, `make_joining_wifi_line`, `make_logo`, `get_label_ink`,
  `centre_ring_block`, `make_route_wrap`, `set_animations_paused`) and their declarations in `widgets.h`.
- Delete ui_kit widgets/models nothing outside ui_kit's own tests and the sim gallery uses: `qr_code`, `art*`
  (+ `art_scene`, `art_snapshots`, `font_art_fu_*`), `weather_icons.h`, `line_chip`, `line_badge`, `alert`,
  `notice_line`, `warning_panel_plan`, `chip`, `reorder` (+ `reorder_plan`), `sticky_header`, `in_place`,
  `search_field`, `ink`, and their host tests; the commute roles (`ring_*`, `row_*`, `big_countdown_value`,
  `compact_value`, `reading`, `big_value`'s countdown fonts, `value_block`, `make_t_mark`) and fonts
  (`font_countdown*`, `font_row_word`, `font_ring_*`); the zh fonts `font_zh_*` and the Inter fallbacks to them;
  `Size`, `Inset` and `Tone` entries only deleted code used (`weather_*`, `ring*`, `line_chip_*`, `route_*`, `logo`,
  `loading_bar`, `event_art`, `commute_card_ver`, …).
- `tools/tabular_digits.py` and its `make_fonts.sh` call (it served only the countdown fonts); `tools/font_deps.txt`:
  drop the two `NotoSansHK-*` lines.
- Keyboard search mode (used only by `search_field`): delete `KeyboardMode::search`, `kSearchLettersMap`
  (`ui_kit/src/model/keyboard_keys.cpp:8-12`), `kSearchLettersCtrl` (`ui_kit/src/ui/keyboard.cpp:59-63,78`), the
  search tests `tests/host/ui_kit/keyboard_keys_test.cpp:38-93` (rewrite `abc_returns_to_letters` `:82-85` with
  `KeyboardMode::full`), and the gallery's search keyboard (`sim/scenarios/sim_scenarios_ui_kit.cpp:166,183`).
  `KeyboardMode` keeps `full` only; the parameter stays.
- Keep: `bilingual_text`, `tap_guard`, `layout_tags`, `text_fit`, `tap_travel`, `pickers` + `time_wheel` (3b needs a
  number picker), `grouped_list`, `segmented`, `text_field`, `password_field`, `keyboard`, the spinner, the Wi-Fi
  glyphs, `tab_bar`, `nav_bar`, `page`, `screen`, `button`, `boot_screen`.
- Copy: remove the rows referenced nowhere (map §5) and the formatters used only by them; keep every row a kept file
  uses; `check_glyphs.py` checks the `en` column only.
- `icons.h`: keep Home, Routines, Stats, Music, Settings, Chevron, Close, Wifi, WifiOff, Error, Check, Add (the lock,
  the signal fan and the back chevron are drawn, not glyphs); drop the rest, incl. the duplicate `E429`
  (`kIconVehicleTypes`) and `kIconTrainFront/Gear/Clock`.
- `page_stack`: keep (3b's Settings chain); rewrite `page_stack_test.cpp` keys to `settings`, `wifi`, `display`.
- Setup: delete `WifiListView::joined`, `failed_network`, the `on_joined`/`on_continue` parameters
  (`setup_views.h:35-45`, `wifi_list.cpp:20-31,40-45,70-72`), `WifiProblem::needs_enterprise_login` and the copy rows
  `wifi_enterprise_detail`, `continue_button` (then unused).
- `main/CMakeLists.txt`: drop `demo` from REQUIRES. Stale comments: `demo_system_time.h:2`, logbook "SL", `tokens.h`
  and `roles.h` commute wording; `check_roles.py` RETIRED entry (`:40-42`).
- Sim: remove the deleted widgets from `sim/scenarios/sim_scenarios_ui_kit.cpp` (gallery keeps type, colours, lists,
  controls, keyboards, tab bar).

- [ ] **Step 1:** `firmware/tools/device.sh build`, then record the font bytes with this one command (same command
  before and after; it sums every `font_*.c.obj` section of `libui_kit.a` in the link map, 811 979 B on `main`
  78f83fd):
  `python3 -I -c 'import re,sys;t=open(sys.argv[1]).read().split("Linker script and memory map",1)[1];print(sum(int(s,16) for s in re.findall(r"0x[0-9a-f]+\s+(0x[0-9a-f]+)\s+\S*libui_kit\.a\(font_\w+\.c\.obj\)",t)))' firmware/build/idf/sibyl_os.map`
  and the app partition's free % from `device.sh build`'s `idf.py size` output.
- [ ] **Step 2:** Delete and trim as listed; `firmware/tools/make_fonts.sh` (the Inter fonts lose their zh fallback);
  fix every build/test/check that names a removed thing.
- [ ] **Step 3: Run** `firmware/tools/test-host.sh` → pass (fewer cases: deleted tests are gone, none newly failing);
  `firmware/tools/sim.sh shots` → 0 failed; `firmware/tools/device.sh build` → ok. Report the font bytes and free %
  before/after (expect ≈ −500 KB).
- [ ] **Step 4: Commit** `refactor: remove the commute code nothing uses`.

### Task 2: Palette, metrics, spacing roles and DESIGN-LANGUAGE

**Files:**
- Create: `ui_kit/include/ui_kit/palette.h` (no LVGL), `tests/host/ui_kit/tokens_test.cpp`
- Modify: `ui_kit/include/ui_kit/tokens.h` (`:16` includes LVGL; palettes `:70-130`, refs `:143-173`, fixed colours
  `:175-210`, spacing `:214-238`), `ui_kit/include/ui_kit/roles.h` (`Tone` `:45-61`, `Gap` `:64-76`),
  `ui_kit/src/ui/roles.cpp` (`gap` `:307-327`, `inset` `:329-344`, `size(Size::status_bar)` `:347`, `text_color`
  `:453-497`, `set_card_shadow`), `ui_kit/src/ui/grouped_list.cpp:154`, `tools/check_roles.py` (`EXEMPT_FILES`
  `:25-26`), `sim/scenarios/sim_scenarios_ui_kit.cpp` (colour gallery names), `docs/DESIGN-LANGUAGE.md`,
  `docs/GLOSSARY.md`

**Interfaces:**
- `palette.h`: `struct PaletteRgb { uint32_t background, label, secondary_label, separator, accent, accent_text,
  accent_fill, warn, off; }`, `inline constexpr PaletteRgb kDarkRgb{…}, kLightRgb{…}` (Global Constraints values), and
  the metrics `kMargin = 20`, `kRadius = 0`, `kSmallRadius = 0`, `kButtonHeight = 48`. `tokens.h` includes it and
  builds `kDarkPalette`/`kLightPalette` (`lv_color_t` fields of the same names) with `to_color`; `palette.h` joins
  `EXEMPT_FILES` in `check_roles.py`.
- Refs: `kColorAccentText`, `kColorAccentFill`, `kColorWarn`, `kColorOff` added; every field the gallery or a widget
  reads maps to one of the nine (iOS fields renamed or aliased; fills that were cards/keys/keyboard become
  `background`, pressed/selected fills `accent_fill`, `tertiary`/`chevron` `off` or `secondary_label`). Delete
  `card_shadow_opa`, `knob_edge_opa` (`tokens.h:122`) and `set_card_shadow` (no shadows). `set_appearance` unchanged.
- `Tone` becomes exactly `normal, quiet, label, accent, warn`: `accent` text uses `accent_text`, `warn` uses `warn`;
  former red/green/orange/yellow/blue uses map to `warn` or `accent`.
- `Gap::under_header` = 12 (a header to the first label; a title to its body; a divider's sides). `Inset::screen` =
  20 (`kMargin`), `Inset::card` stays 20. `Size::status_bar` = 32 (the line inside it).
- `docs/DESIGN-LANGUAGE.md`: "Our rules" table: dim 55 % → 62 % (`#9A9EA2` / `#676767`), light warn `#9A6417`, add
  rows accent_text, accent_fill, off with the opaque values; "Close or back": the Edit example's `CONNECT` → `JOIN`;
  add the header rule under "Close or back": "A page with a title has the Pairing header: a `‹` chevron in a 48 px
  target, then the title in `item`. A page without a title has the Keyboard header: `‹ BACK`, no title. The first-run
  Wi-Fi list has no back: its title starts at x = 20." Add "Pressed: `accent_fill`" to "Our rules".
- `docs/GLOSSARY.md`: a "Device screens" section with `Status bar`, `Header` (the two kinds above), `Status word`
  (the status bar's right-hand word, `NOT PAIRED` until plan 4) — terms the later tasks use.

- [ ] **Step 1: Failing test** `tokens_test.cpp`: `kDarkRgb.background == 0x0B1016`, `.label == 0xF2F5F7`,
  `.secondary_label == 0x9A9EA2`, `.separator == 0x244B54`, `.accent == 0x5FD4E6`, `.accent_text == 0x5FD4E6`,
  `.accent_fill == 0x15282F`, `.warn == 0xE6B35F`, `.off == 0x3E4248`; `kLightRgb` the light values from Global
  Constraints; `kMargin == 20`, `kRadius == 0`, `kSmallRadius == 0`, `kButtonHeight == 48`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL (missing `palette.h`).
- [ ] **Step 3: Implement** as in Interfaces.
- [ ] **Step 4: Run** host tests → pass; `sim.sh shots` and `SIM_LIGHT=1 firmware/tools/sim.sh shots` → 0 failed.
- [ ] **Step 5: Commit** `feat: SIBYL palette and metrics`.

### Task 3: Saira fonts, line boxes and outline icon fonts

**Files:**
- Modify: `tools/make_fonts.sh`, `tools/font_deps.txt` (add
  `Saira-VariableFont.ttf https://raw.githubusercontent.com/google/fonts/3cfea32a77637ada0e209f10d9f91e7ff9d2a32f/ofl/saira/Saira%5Bwdth,wght%5D.ttf 9d050fc5a01c85f74c4257c207d50b55d1e40c37308c642f974a2c5003231dde`;
  drop `inter-4.1.zip`), `tools/check_glyphs.py` (`TEXT_FONTS`, `LATIN_EXTRA`, digit-width check),
  `ui_kit/include/ui_kit/{fonts.h,type_tokens.h,icons.h}` (each icon line keeps its `// <material name>` comment:
  `tools/icon_chars.py` checks it against the codepoints file),
  `ui_kit/src/ui/roles.cpp` (`get_style` `:36-75`, `apply_role` `:99-103`, `icon`, `icon_large` `:671`),
  `ui_kit/src/ui/text_line.cpp` (`:34-76`), every other direct `&font_…` use (`keyboard.cpp:191,342`,
  `screen.cpp:23`, `widget_internal.cpp:23`, `pickers.cpp:20`, `tab_bar.cpp:42`, `roles.cpp:630,645,674`),
  `components/app/src/ui/safe_start.cpp:20`, `setup/src/ui/wifi_unusable.cpp:27`, `ui_kit/src/ui/fonts/*.c`
  (regenerated)
- Create: `tools/freeze_tnum.py`, `tools/fix_font_metrics.py`

**Interfaces:**
- Fonts (Saira, `--bpp 4`, kerning kept): `font_label` (12·500), `font_button` (15·500), `font_body` (16·400),
  `font_item` (20·400), `font_title` (28·300), `font_readout` (44·300, `0-9 : . / − %` and `A-Z` for units); icon
  fonts `font_icon` 22, `font_icon_tab` 20, `font_icon_small` 16 (Global Constraints instance). The Inter fonts,
  `font_footnote`, `font_headline`, `font_title2`, `font_icon_large` and `icon_large` are deleted;
  `safe_start.cpp:20` and `wifi_unusable.cpp:27` drop their big icon now (Task 9 lays both pages out).
- Text font ranges: `0x20-0x7E`, `0xA0-0x17F`, and `– — · • → ← − … ‹ › × ° ’ “ ”`; drop `⇧ ⌫ ● ✓ ★ ☆` from
  `latin_symbol_ranges` (`make_fonts.sh:58`) and `LATIN_EXTRA` (`check_glyphs.py`): ⇧ and ⌫ come from the icon font
  (Task 6), the others are no longer used.
- `freeze_tnum.py <in.ttf> <out.ttf>`: points the cmap entries U+0030–U+0039 at their `tnum` single substitutes from
  GSUB (run on each static Saira instance before `lv_font_conv`). `check_glyphs.py`: every text font's `0`–`9` have
  one advance width.
- `fix_font_metrics.py <font.c> <box>` (after `fix_font_cmaps.py`): `.line_height = box`;
  `.base_line = box − round((box − 1.574·size)/2 + 1.135·size)` → label 16/4, button 20/5, body 22/5, item 26/6,
  title 32/6, readout 44/7. It prints every glyph whose box leaves the line box; `Ģ Ķ Ļ Ņ Ŗ` in `title` (1–2 px
  clipped below) are accepted, anything else fails the script.
- `get_style` (font, line box, letter space per role), with the role names of today mapped to the new fonts:
  old `title` (nav) and `body` → `font_item` 26; `quiet`, `countdown_word` → `font_body` 22; `caption`, `date_line` →
  `font_label` 16 +2; `button` → `font_button` 20 +2; `heading` → `font_title` 32 +1; `big_value` → `font_readout`
  44. `apply_role` sets leading 0 and pad 0 (the font's line height is the box). `text_line.cpp` drops its own
  `get_font`/`get_letter_space` and uses the role map (`internal::get_role_font`, `internal::get_role_letter_space`
  exposed from `roles.cpp`). `type_tokens.h` describes exactly the six styles and three icon fonts.
- `icons.h` codepoints per Global Constraints (`kIconRoutines` → `notes` `E26C`); add `kIconChevronLeft`,
  `kIconChevronRight`, `kIconShift`, `kIconBackspace`.

Ruling: tabular digits come from freezing Saira's own `tnum` and kerning stays on (no `--no-kerning`, no
`tabular_digits.py`). Cost if wrong: `freeze_tnum.py` is replaced by per-glyph advance patching, one tool.
Ruling: `Ģ Ķ Ļ Ņ Ŗ` may clip 1–2 px at the bottom in `title`. Cost if wrong: title box 34 instead of 32 for one role.

- [ ] **Step 1: Failing check:** add the digit-width check to `check_glyphs.py` and point `TEXT_FONTS` at the six new
  names; `firmware/tools/test-host.sh` → FAIL (the fonts don't exist yet).
- [ ] **Step 2: Implement** `make_fonts.sh`: instance Saira at wght 300/400/500 wdth 100 with
  `fontTools.varLib.instancer`, `freeze_tnum.py`, `lv_font_conv`, `fix_font_cmaps.py`, `fix_font_metrics.py`;
  instance Material Symbols Rounded per Global Constraints for the three icon fonts; drop the Inter fonts. Then the
  roles and every direct font use as in Interfaces. Run `firmware/tools/make_fonts.sh`.
- [ ] **Step 3: Run** `firmware/tools/test-host.sh` → pass; `firmware/tools/sim.sh shots` → 0 failed
  (`sim_layout_check` §1: every text height a whole multiple of its line box); look at `build/sim-shots/ui_kit.type.png`
  (Read tool): Saira at every size, digits line up in a column.
- [ ] **Step 4: Run** `firmware/tools/device.sh build` → ok; report font bytes (Task 1's command) vs Task 1.
- [ ] **Step 5: Commit** `feat: Saira fonts and outline icon fonts`.

### Task 4: Type-scale roles and upper-casing

**Files:**
- Create: `ui_kit/include/ui_kit/text_case.h` + `ui_kit/src/model/text_case.cpp`,
  `tests/host/ui_kit/text_case_test.cpp`
- Modify: `ui_kit/include/ui_kit/roles.h`, `ui_kit/src/ui/roles.cpp` (`make_label` `:141-146`, `set_cut_text`
  `:546-552`, `attach_cut` `:554-560`, `set_text` `:585-591`, `text_width` `:398-401`, `count_lines` `:417-425`,
  `fit_lines` `:427-451`), `ui_kit/src/ui/text_line.cpp` (`:19-32`, `add_span`/`lay_out` `:83-130`,
  `update_text_line`), `ui_kit/src/ui/password_field.cpp:65-66`, `ui_kit/src/ui/keyboard.cpp:143-146`,
  `components/app/src/ui/find_label.cpp` (`:28`, `:36`, `:42`), `components/app/src/ui/safe_start.cpp:22`,
  `setup/src/ui/*.cpp`, `setup/include/setup/setup_parts.h`, `sim/sim_layout_check.cpp` (`:36-55`, `:364-365`, new
  §8), `sim/scenarios/sim_scenarios_ui_kit.cpp:43-58`, every other `Role::` user (grep), `tests/host/copy/copy_test.cpp`

**Interfaces:**
- `std::string to_upper_latin1(std::string_view utf8)`: a–z and the Latin-1 lower letters U+00E0–U+00FE (not U+00F7)
  map to their capitals; `ß`, `ÿ`, digits, punctuation and every byte outside them are unchanged.
- Rename in this order (so no use changes meaning midway): old `title` → `item`; old `body` → `item`; `date_line` →
  `label` (the status clock, `Tone::label`); `quiet` and `countdown_word` → `body` with the secondary colour;
  `caption` → `label`; `heading` → `title`; `big_value` → `readout`; delete `trip_strip`. The enum is exactly
  `label, body, item, button, title, readout`.
- `roles.cpp` gets one helper `std::string shown_text(Role, std::string_view)` (upper-cased for `label`, `button`,
  `title`; as given otherwise), called in `make_label`, `set_text`, `set_cut_text`/`attach_cut` (store the shown text
  as `*whole`), `text_line`'s `add_span`, `lay_out` and `update_text_line`, and in `text_width`, `count_lines`,
  `fit_lines`. `password_field.cpp:65-66` calls `ui_kit::set_text` instead of `lv_label_set_text`; `keyboard.cpp`
  upper-cases `return_key.word` when it builds the map.
- `find_label.cpp`: a label, span line or key matches when its text equals `text` or `to_upper_latin1(text)` (one
  place; covers the sim, the walks and the serial `tap`, incl. `get_keyboard_key_centre`).
- `sim_layout_check.cpp` §8: every label tagged `label`, `button` or `title` has `text == to_upper_latin1(text)`.

Ruling: `title` upper-cases too (DESIGN-LANGUAGE "title … UPPERCASE"); network names therefore never go in a `title`
(Task 9 puts them in the header, `item`). Cost if wrong: one line in `shown_text`.

- [ ] **Step 1: Failing tests** `text_case_test.cpp`: `to_upper_latin1("join") == "JOIN"`, `("café") == "CAFÉ"`,
  `("ß") == "ß"`, `("v1.1.0") == "V1.1.0"`, `("åäö") == "ÅÄÖ"`, `("網") == "網"`, `("") == ""`. `copy_test.cpp`:
  `get_copy(CopyId::join, Language::en) == "Join"` and `get_copy(CopyId::wifi_choose, Language::en) ==
  "Choose your network"` (the table keeps its case).
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL (missing header).
- [ ] **Step 3: Implement** as in Interfaces; add §8 to `sim_layout_check.cpp`.
- [ ] **Step 4: Run** host tests → pass; `firmware/tools/sim.sh shots` → 0 failed: the existing `setup*` and
  `app_states` scenarios pass unchanged (their `word(CopyId::…)` lookups find the upper-cased labels through
  `find_label`), §8 holds on every shot, and `setup` still shows `Hemma` (not `HEMMA`). Add to `setup.password`: after
  a tap on the SHOW toggle the toggle reads `HIDE`. Look at `ui_kit.type.png`: one line per role — label, body, item,
  button, title, readout (`07:42 1 / 2`) — label/button/title upper case with tracking.
- [ ] **Step 5: Commit** `feat: the type scale's roles and upper-casing`.

### Task 5: Outline widgets: buttons, lists, fields, segmented, scroll column, spinner, Wi-Fi glyphs

**Files:**
- Modify: `ui_kit/src/ui/button.cpp` (`:12-52`, `set_button_enabled` `:78-103`), `grouped_list.cpp` (`:30-58`,
  `:150-154`), `widget_internal.cpp` (`make_chevron` `:109-129`), `segmented.cpp` (`:20-38`), `text_field.cpp`
  (`:32-35`), `password_field.cpp` (`:34-37`, `:58-70`), `screen.cpp` (`make_scroll_column` `:32`), `spinner.cpp`,
  `wifi_icons.cpp`, `ui_kit/include/ui_kit/widgets.h`, the callers of changed signatures
  (`setup/src/ui/wifi_password.cpp:36-39`, `sim/scenarios/sim_scenarios_ui_kit.cpp`)

**Interfaces:**
- Buttons (same function names): primary (`filled`) = 1 px `accent` outline + `accent_fill` + `accent_text`;
  secondary (`plain`) = 1 px `separator` outline + `label` text; destructive = 1 px `warn` outline + `warn` text;
  disabled = 1 px `off` outline + `secondary_label` text; all 48 px tall, padding 0 16, the parent's content width,
  radius 0, `Role::button`; pressed fill `accent_fill`.
- List: no card fill, radius, `clip_corner` or shadow (`grouped_list.cpp:150-154`); rows have no side inset: the
  title starts at the row's left edge (x = 20 in a page) and the right glyphs end at its right edge (x2 = 459); a
  1 px `separator` line over the group and under each row, spanning the row's full width (20–460); rows ≥ 56 px;
  title `Role::item`, value `Role::body` dim; chevron = `kIconChevronRight` in `font_icon_small` (16 px),
  `secondary_label`; pressed row `accent_fill`. New: `void set_row_enabled(lv_obj_t* row, bool is_enabled)` (not
  clickable when false; look unchanged) and `void set_row_trailing_text(lv_obj_t* row, std::string_view text)`
  (replaces the row's right glyphs/value with `text` in `Role::body` dim; empty: glyphs back).
- Segmented: 1 px `separator` outline, 42 px segments, padding 0 12, min width 64; selected `accent_fill` +
  `accent_text`, other `secondary_label`.
- Text/password field: 48 px, padding 0 12, 1 px outline: `accent` focused, `separator` otherwise, `warn` while
  `set_field_error(field, true)` (new); text `Role::item`; caret 2 × 24 px `accent`. `make_password_field` loses its
  placeholder parameter (the label above says it); `SHOW`/`HIDE` is text only (`Role::button`, `secondary_label`)
  inside the field at its right end, a 48 px touch target, no outline.
- Scroll column (`make_scroll_column`): scrollbar mode `LV_SCROLLBAR_MODE_AUTO`, `LV_PART_SCROLLBAR` width 2,
  `pad_right` 8 from the screen's right edge, colour `off`, radius 0 (thumb `x1..x2` = 470..471).
- Spinner: 16 × 16 px, arc 2 px in `accent`, track none.
- Wi-Fi glyphs: lit signal bars `label`, unlit `off`; lock `secondary_label`; both end at the row's right edge.

Ruling: the scroll thumb shows whenever the column is taller than the screen (`AUTO`, as the Settings mockup draws
it), not only while scrolling. Cost if wrong: one mode constant.
Ruling: Wi-Fi glyph colours as above (no mockup has them). Cost if wrong: two colour refs in `wifi_icons.cpp`.

- [ ] **Step 1: Failing sim checks** in `sim/scenarios/sim_scenarios_ui_kit.cpp` (`ui_kit.lists`, `ui_kit.controls`):
  a list row's title label `x1 == 20` and its chevron's `x2 == 459`; the line under a row spans x 20..459; a primary
  button is 48 px tall with border width 1 and border colour `kColorAccent`; a text field marked with
  `set_field_error` has border colour `kColorWarn`; the gallery's scroll column has scrollbar width 2 and `pad_right`
  8 on `LV_PART_SCROLLBAR`.
- [ ] **Step 2: Run** `firmware/tools/sim.sh shot ui_kit.lists ui_kit.controls` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** host tests → pass; `sim.sh shots` and `SIM_LIGHT=1 … shots` → 0 failed; look at
  `ui_kit.lists.png`, `ui_kit.controls.png` next to `Settings.dc.html` (markup and `c` values): outlines, no fills, no
  radius, full-width lines.
- [ ] **Step 5: Commit** `feat: outline buttons, lists, fields and controls`.

### Task 6: The mockup keyboard

**Files:**
- Modify: `ui_kit/src/ui/keyboard.cpp` (`:27-37`, key widths `:44-86`, `press_return` `:158-163`, `draw_return_key`
  / `draw_key` `:188-241`, `on_any_tap` `:256-267`, `:331-344`, `attach_keyboard` `:372-384`), `ui_kit/src/model/
  keyboard_keys.cpp` (`:8-32`), `ui_kit/include/ui_kit/widgets.h` (`ReturnKey` `:391-395`, `:417-426`),
  `components/copy/include/copy/copy_table.inc`, `tests/host/ui_kit/keyboard_keys_test.cpp`,
  `sim/sim_layout_check.cpp` (§4 `:394-440`, §5), `setup/src/ui/wifi_password.cpp:71-77` (callers)

**Interfaces:**
- Look: keys 52 px, row and column gap 4, padding 8 left/right/bottom, 0 top: keyboard 228 px, its bottom on the
  screen's (`y2 == 479`); key = 1 px `separator` outline, no fill, radius 0; letters `font_item`, `label` colour; word
  keys (`123`, `ABC`, `#+=`, the return key) `font_button`, tracking 2, upper-cased; pressed key `accent_fill`.
- Space: `kKeySpace` stays `" "` (it types a space; `get_page_after_key` and the sim lookup are unchanged).
  `draw_key` draws the space key's label as the copy row `key_space` (new: `COPY(key_space, "Space", "Space",
  "Space")`), upper-cased, `font_button` with tracking 2, `secondary_label`.
- Shift/delete: map texts stay `⇧`/`⌫` (the keys' identities); `draw_key` swaps the label's font to `font_icon` and its
  text to `kIconShift` / `kIconBackspace`, centred as `use_word_font` does. Active shift = primary style (1 px `accent`
  outline + `accent_fill` + `accent_text`).
- Return key: enabled = primary style; disabled = 1 px `off` outline + `secondary_label` text, inert.
  `ReturnKey { std::string word; std::function<void()> on_return; std::function<bool(std::string_view text)> is_ready
  = {}; }` replaces `needs_text`: the key is enabled when `is_ready` is empty or returns true for the text area's text
  (re-checked on every change). New `void set_keyboard_enabled(lv_obj_t* keyboard, bool is_enabled)` (false: no key
  responds, the return key draws disabled) and `bool is_return_key_enabled(lv_obj_t* keyboard)` (for the sim).
- Pinned keyboard: new `void pin_keyboard(lv_obj_t* keyboard, lv_obj_t* textarea)`: shown and the text area focused
  for the screen's life; the return key, a tap outside (`on_any_tap`) and scrolls never hide it (no
  `attach_keyboard` / `hide_keyboard_on_scroll` for it). `attach_keyboard` keeps today's behaviour for other screens.
- Layout (no å ä ö; owner approved the Keyboard mockup). Rows, key widths in buttonmatrix units:
  lower `q w e r t y u i o p` (2 each) / hidden 1, `a s d f g h j k l` (2 each), hidden 1 / `⇧` 3,
  `z x c v b n m` (2 each), `⌫` 3 / `123` 3, space 10, return 5. Upper: the same in capitals. Digits:
  `1 2 3 4 5 6 7 8 9 0` / `- / : ; ( ) $ & @ "` / `#+=` 3, `. , ? ! '` (2 each), `⌫` 3 / `ABC` 3, space 10,
  return 5. Symbols: `[ ] { } # % ^ * + =` / `_ \ | ~ < > £ ¥ § •` / `123` 3, `. , ? ! '`, `⌫` 3 / `ABC` 3,
  space 10, return 5. Row 3 has no hidden keys. `kLetterPageCtrl`/`kSignPageCtrl` match the maps (`show_page`
  asserts, `:140-142`).

Ruling: the space key's label comes from a new copy row and is drawn, its map text stays `" "`. Cost if wrong: none
for typing; the label could move to a map text later with a lookup change in §4.

- [ ] **Step 1: Failing tests** `keyboard_keys_test.cpp`: the full layout's lower rows are exactly the rows above
  (row 3 `{"⇧","z","x","c","v","b","n","m","⌫"}`), the bottom row is `{"123", kKeySpace, kKeyReturn}`,
  `kKeySpace == " "`, and neither lower nor upper contains `å ä ö Å Ä Ö`. `sim_layout_check.cpp` §4: keep finding the
  space key by its text `" "`; replace the centring rule with: the space key's left edge is the page key's right
  edge + 4 and its width is 10/18 of (keyboard width − 16 − 8) ± 2 px. §5: the keyboard is 228 px tall, its keys 52,
  its `y2 == 479`, its last key row's `y2 == 471`.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL; `firmware/tools/sim.sh shot ui_kit.keyboard_letters` →
  FAIL.
- [ ] **Step 3: Implement**; `wifi_password.cpp` passes `is_ready` (empty for now) and keeps `attach_keyboard` until
  Task 9.
- [ ] **Step 4: Run** host tests → pass; `sim.sh shots` and `SIM_LIGHT=1 … shots` → 0 failed; look at
  `ui_kit.keyboard_{letters,digits,symbols}.png` next to `Keyboard.dc.html`: outlined keys, `SPACE`, outline ⇧ ⌫.
- [ ] **Step 5: Commit** `feat: the mockup keyboard`.

### Task 7: Status bar, header, tab bar and the boot screen

**Files:**
- Modify: `ui_kit/src/ui/nav_bar.cpp` (`make_status_line`, `add_status_clock` `:52-65`, `make_nav_bar` `:80-108`),
  `ui_kit/include/ui_kit/widgets.h` (`:121-132`), `ui_kit/src/ui/tab_bar.cpp` (`:12-75`),
  `app_shell/src/ui/frame.cpp` (`:36-51`, `get_frame_key` `:77-81`, `update_frame` `:83-90`),
  `ui_kit/src/ui/boot_screen.cpp` (`:21-30`), `copy/include/copy/copy_table.inc`
  (`COPY(status_not_paired, "NOT PAIRED", "NOT PAIRED", "NOT PAIRED")`), `sim/scenarios/sim_scenarios_app.cpp`,
  `sim/scenarios/sim_scenarios_start_up.cpp`, `sim/scenarios/sim_scenarios_ui_kit.cpp:113`

**Interfaces:**
- Status bar `make_status_line(parent)`: 32 px incl. a 1 px `separator` line under it, padding 20 at the sides, a
  flex row with `LV_FLEX_ALIGN_SPACE_BETWEEN` (no `place_in_bar middle`); always two children: child 0 the clock
  (`text_line`, `Role::label`, `Tone::label`, tabular; empty while there is no clock), child 1 the status word
  (`Role::label`, dim; empty unless set). `set_status_clock(bar, text)`, `set_status_word(bar, text)`.
- Frame: `make_frame` keeps its child order (status bar 0, content 1, tab bar 2); the frame's status word is
  `status_not_paired` (until plan 4 adds sync). `update_frame` updates child 0's parts and never compares the child
  count; `get_frame_key` drops the clock flag.
- Header `make_nav_bar(parent, title, on_back, back_label)`: 56 px, a 1 px `separator` line under it.
  Title and back (Pairing header): left padding 8, a 48 × 48 back target with `kIconChevronLeft` in `font_icon_tab`
  (20 px, `label`) centred, gap 4, the title `Role::item` from x = 60, one line, ends with `…` before x = 460.
  Back without title (Keyboard header): left padding 8, a 48 px tall back button with inner padding 4 left / 8 right:
  chevron 20 px, gap 4, `back_label` (`Role::button`, `label`). Title without back: the title `Role::item` at x = 20.
  `make_back_link` and `title_icon` go if nothing uses them.
- Tab bar: 56 px, no border on the bar; each tab draws its own top edge: unselected 1 px `separator`, selected 2 px
  `accent`; five equal columns; icon (`font_icon_tab`, 20 px) above the label (`Role::label`), gap 4, the pair
  centred; selected `accent_text`, others `secondary_label`; pressed `accent_fill`. Glyphs: home `E9B2`, notes
  `E26C`, bar_chart `E26B`, music_note `E405`, tune `E429`. Child order unchanged (sim finds tabs by label).
- Boot screen: `background`; the heading in `Role::title` (`label` colour), centred, one line.

- [ ] **Step 1: Failing sim checks:** `sim_scenarios_app.cpp` (`app`): the status bar is 32 tall and its clock's
  `x1 == 20`; `NOT PAIRED`'s `x2 == 459` (±1 for the trimmed tracking); the selected tab's top edge is 2 px of
  `kColorAccent`, the others 1 px of `kColorSeparator`; every tab label is fully visible (`ROUTINES`/`SETTINGS` with
  tracking); after `update_frame` with a new clock text the screen count (`make_screen` counter) is unchanged.
  `ui_kit` gallery header (`sim_scenarios_ui_kit.cpp:113`): a titled header's title label `x1 == 60`.
  `sim_scenarios_start_up.cpp` (`start_up`): `ui_kit::text_width(Role::title, make_boot_heading("1.2.3")) <= 440`
  and the shown heading is one line (height 32).
- [ ] **Step 2: Run** `firmware/tools/sim.sh shot app start_up ui_kit.lists` → FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `sim.sh shots`, `SIM_LIGHT=1 … shots` → 0 failed; look at `app.png` and `start_up.png` next to
  `Home.dc.html`'s status bar and nav: clock left, `NOT PAIRED` right, line under; tabs with outline icons over labels,
  HOME marked.
- [ ] **Step 5: Commit** `feat: mockup status bar, header, tab bar and boot screen`.

### Task 8: Setup flow: a refused password, TRY AGAIN, JOIN readiness

**Files:**
- Modify: `components/app/include/app/model/setup_flow.h`, `components/app/src/model/setup_flow.cpp` (`:29-49`),
  `tests/host/app/setup_flow_test.cpp` (`:37-45`, `:103-113`), `components/network/include/network/model/
  wifi_credentials.h`, `components/network/src/model/wifi_credentials.cpp:12`, `tests/host/network/
  wifi_credentials_test.cpp`, `components/app/src/ui/setup_controller.{h,cpp}` (`open_wifi_list` `:132-161`,
  `choose_network` `:163-173`, `open_wifi_password` `:175-199`, `start_join` `:201-215`, `on_join_done` `:225-228`,
  `open_wifi_unusable` `:235-241`), `setup/include/setup/setup_views.h`, `setup/src/ui/{wifi_list,wifi_password,
  wifi_unusable}.cpp` (only to compile with the new view fields; their look is Task 9),
  `components/copy/include/copy/copy_table.inc`, `sim/scenarios/sim_scenarios_setup.cpp` (`open_unusable` `:55-66`)

**Interfaces:**
- `network::is_wpa_password(std::string_view)`: 8–63 bytes, or exactly 64 hex digits (bytes, as the radio takes
  them); `make_wifi_credentials` uses `password.empty() || is_wpa_password(password)`.
- `SetupState` gains `bool is_password_join` (set by `PasswordEntered`, cleared by `NetworkPicked`). New event
  `TryAgain{}`. `next_setup_state`:
  - `JoinDone{wrong_password}` in `joining`: `done` if `is_saved_network_at_boot` (unchanged), else `wifi_password` if
    `is_password_join`, else `wifi_unusable`.
  - `JoinDone{failed}`, `JoinTimedOut`: unchanged (`done` at boot with a saved network, else `wifi_unusable`).
  - `TryAgain` in `wifi_unusable` → `joining` (keeps `is_password_join`); elsewhere nothing.
  - Update the header comment's diagram to match.
- `SetupController`:
  - `on_join_done(wrong_password)` on a password join sets `password_error_ = wifi_wrong_password` before `apply`; the
    typed `password_` is kept; the error stays until the next JOIN (`start_join` clears it).
  - `start_join`: an invalid password returns without an error (the JOIN key can't send one); the too-short message
    is gone (`:205-210`).
  - `try_again()`: `apply(TryAgain{})`, then `network_.start_join` with the chosen network and the kept password.
    `is_joining_with_password_` is no longer cleared by `open_wifi_unusable` (`:238`): a retry shows its joining state
    where the first join did.
  - `joining_row_`: the list row an open network was picked from; `WifiListView::joining_row` is set while joining it.
  - Delete `is_password_keyboard_shown_` and the view's keyboard-shown plumbing (the keyboard is pinned, Task 9).
- Views (`setup_views.h`): `WifiListView` gains `std::optional<size_t> joining_row` (keeps `is_joining` for the
  saved-network-at-boot list, no row); `WifiPasswordView` drops `is_keyboard_shown`/`on_keyboard_shown`, gains
  `std::function<bool(std::string_view)> is_password_ready` (the controller passes `network::is_wpa_password`; the
  page passes it as the return key's `is_ready`); `open_wifi_unusable(view, on_back, on_try_again)` (`on_try_again`
  empty for the 5 GHz page).
- Copy: `COPY(try_again, "Try again", "Try again", "Try again")`; `wifi_cant_join_detail` becomes
  `"Check that the router is on and in range, then try again."` in all three columns; `wifi_cant_join` and
  `choose_network` are deleted when nothing uses them (after Task 9's pages, grep).

Ruling: only a join started from the password page returns to it on `wrong_password`; an open network's refusal
still shows the can't-join page. Cost if wrong: one condition in `next_setup_state` and its test.
Ruling: the error line stays until the next JOIN, not until the next key. Cost if wrong: one reset in the controller.
Ruling: TRY AGAIN shows its joining state where the first join did (password page with the text kept for a locked
network, the tapped list row for an open one). Cost if wrong: the controller's `show()` choice for `joining`.
Ruling: the JOIN key counts the WPA length in bytes, as `make_wifi_credentials` does. Cost if wrong: a non-ASCII
7-character password counted as 8+; the router then refuses it and the error line shows.

- [ ] **Step 1: Failing tests** `setup_flow_test.cpp`: "a refused password returns to the password page" (boot
  without network → `NetworkPicked{true}` → `PasswordEntered` → `JoinDone{wrong_password}` → `wifi_password`);
  "a failed or timed-out password join shows the can't-join page" (same path, `failed`, `JoinTimedOut` →
  `wifi_unusable`); "an open network's refusal shows the can't-join page" (`NetworkPicked{false}` →
  `JoinDone{wrong_password}` → `wifi_unusable`); "TRY AGAIN joins again" (`wifi_unusable` + `TryAgain` → `joining`;
  `TryAgain` on `wifi_list`, `wifi_password`, `joining` changes nothing); "TRY AGAIN after a refused password join
  keeps it a password join" (→ `JoinDone{wrong_password}` → `wifi_password`). Change `:103-113` ("the owner-picked
  path…") to expect `wifi_password` for `wrong_password` and `wifi_unusable` for the other two; `:93-101` (saved
  network at boot → `done` for all three) stays as is. `wifi_credentials_test.cpp`: `is_wpa_password` false for `""`,
  7 bytes, 65 bytes, 64 non-hex; true for 8, 63 bytes and 64 hex digits.
- [ ] **Step 2: Run** `firmware/tools/test-host.sh` → FAIL.
- [ ] **Step 3: Implement** model, `is_wpa_password`, controller and views; `wifi_unusable.cpp`'s button becomes
  `try_again` → `on_try_again` (none on the 5 GHz page); `sim_scenarios_setup.cpp` `open_unusable` expects
  `word(CopyId::try_again)` instead of `choose_network`. Until Task 9 pins it, `wifi_password.cpp` calls
  `attach_keyboard(…, !view.is_joining)` without `on_shown`.
- [ ] **Step 4: Run** host tests → pass; `firmware/tools/sim.sh shots` → 0 failed (`setup.offline` still ends on
  HOME); `firmware/tools/sim.sh walk setup.join` → ok.
- [ ] **Step 5: Commit** `feat: a refused password returns to its page; TRY AGAIN`.

### Task 9: Setup pages and safe start from the mockups

**Files:**
- Modify: `setup/src/ui/{setup_parts.cpp,wifi_list.cpp,wifi_password.cpp,wifi_unusable.cpp}`,
  `setup/include/setup/setup_parts.h`, `ui_kit/src/ui/page.cpp` (`make_page` `:9-39`), `ui_kit/include/ui_kit/
  widgets.h` (`make_page`), `components/app/src/ui/safe_start.cpp`, `components/app/src/ui/setup_controller.cpp`
  (`open_wifi_list` 5 GHz branch `:133-141`), `components/demo/include/demo/demo_wifi_radio.h`,
  `components/demo/src/service/demo_wifi_radio.cpp` (`:12-19`, `:42-59`), `sim/sim_app.{h,cpp}` (`AppStart`),
  `sim/sim_display.{h,cpp}`, `sim/scenarios/sim_scenarios_setup.cpp`, `sim/scenarios/sim_scenarios_app.cpp`,
  `sim/scenarios/sim_scenarios_app_states.cpp`, `components/copy/include/copy/copy_table.inc`

**Interfaces:**
- `make_page(title, on_back, back_label)`: status bar (Task 7, no clock, no status word), header (Task 7 rule), the
  scroll column; no footer (delete `has_footer`, the footer hairline, `add_main_button`, `make_message_state`,
  `make_prompt` when nothing calls them). `open_wifi_password` uses the same status bar and header.
- Network list (`wifi_list.cpp`): header title `setup_wifi_title`, no back (first run: title at x = 20);
  `Gap::under_header` (12); the label line: `wifi_choose` (`Role::label`) at x = 20 and, while scanning or while a
  saved network joins at boot (`is_joining`, no `joining_row`), the 16 px spinner at its right end (`x2 == 459`);
  `Gap::tight` (4); the networks group (Task 5 list, lines x 20–460): name `Role::item` as given, cut with `…`, lock
  and signal glyphs at the right; empty scan: `wifi_none_found` in `Role::body` dim instead of the group;
  `Gap::between_groups` (24); a group of its own with one row `wifi_not_listed` (`Role::item`, 16 px chevron,
  `on_not_listed`), always last. While `joining_row` is set: that row's glyphs are replaced by `wifi_joining`
  (`set_row_trailing_text`, `Role::body` dim) and every row, the not-listed row included, is `set_row_enabled(false)`.
- Password page (`wifi_password.cpp`): status bar; Pairing header (back chevron + network name, `Role::item`, as
  given, `…`); `Gap::under_header`; label `password` (`Role::label`); 4 px; the password field (48 px, no
  placeholder, `SHOW`/`HIDE` inside); 8 px; one 22 px line: the error `wifi_wrong_password` (`Role::body`, `warn`)
  with the field `set_field_error(true)`, or while joining `wifi_joining` (`Role::body` dim, no spinner, no error
  outline); the keyboard `pin_keyboard`-ed at the bottom, return key `join` with `is_ready = view.is_password_ready`;
  while joining `set_keyboard_enabled(false)` and the text area disabled. No JOIN button under the field (delete
  `wifi_password.cpp:54-69`, the button and its handler; no `attach_keyboard`, no `hide_keyboard_on_scroll`).
- Can't-join page (`wifi_unusable.cpp`, `cant_join`): status bar; Pairing header (back chevron → the list, the
  network name in the title spot, `Role::item`, as given; no name: the Keyboard header `‹ BACK`); `Gap::between_cards`
  (16); title `wifi_cant_join_unnamed` (`Role::title`), left at x = 20; `Gap::under_header` (12);
  `wifi_cant_join_detail` (`Role::body`, text colour), left; `Gap::between_groups` (24); primary button `try_again`,
  440 px wide (x 20–460). No icon, nothing centred.
- 5 GHz page (`only_5ghz`): status bar; Keyboard header `‹ BACK` (back → the list); 16 px; title `wifi_not_listed`
  (`Role::title`) at x = 20; 12 px; `wifi_5ghz_detail` (`Role::body`, text colour); 16 px; `wifi_5ghz_fix`
  (`Role::body`, text colour). No button.
- Safe start (`safe_start.cpp`): the can't-join layout without a header: status bar, 16 px, title `safe_start`
  (`Role::title`), 12 px, `safe_start_detail` (`Role::body`, text colour), 24 px, primary button `safe_start_retry`
  440 px wide.
- Demo radio: `AppStart` gains `std::vector<network::AccessPoint> extra_networks`; `start_sim_app` passes them to
  `DemoWifiRadio::add_network(network::AccessPoint)` before the first scan; the scan returns the three demo networks
  then the extra ones; a locked extra network joins with `kDemoWifiPassword` and refuses another password with
  `auth_failed` (as Hemma); an open one joins.
- `sim_display`: `std::optional<uint32_t> read_sim_pixel(int32_t x, int32_t y)` (RGB888 of the rendered RGB565
  frame, as `write_screen_png` renders it). Colour checks compare after `lv_color_to_u16` of the expected colour.

Ruling: setup pages show the status bar with neither clock nor status word (no time before the first join; NOT PAIRED
belongs to the app frame). Cost if wrong: one `set_status_word` call in `make_page`.
Ruling: no JOIN button under the password field (DESIGN-LANGUAGE "Keyboard": no separate done button); the pinned
keyboard's return key is the only join. Cost if wrong: a button and 64 px of the page's budget.
Ruling: the can't-join page's only button is TRY AGAIN; the way back is the header's chevron. Cost if wrong: one
secondary button.
Ruling: while an open network joins, no row responds, "Don't see your network?" included. Cost if wrong: one
`set_row_enabled` call.
Ruling: the password page's joining line has no spinner (the dim `wifi_joining` and the disabled JOIN key say it).
Cost if wrong: a 16 px spinner on that line.
Ruling: safe start takes the can't-join layout (its big icon went in Task 3). Cost if wrong: one page's layout.
Ruling: scenarios that type drive the sim finger inside the scenario (`start_sim_finger()` before `start_sim_app`,
then `run_sim_walk` with `WalkSteps`), so `sim.sh shots` runs their checks. Cost if wrong: they become walks run by
`sim.sh walk <name>` with the same steps.

- [ ] **Step 1: Failing sim scenarios** (`sim_scenarios_setup.cpp`; budget for the password page:
  32 + 56 + 12 + 16 + 4 + 48 + 8 + 22 = 198 ≤ 480 − 228 = 252):
  - `setup`: the list label's `x1 == 20`; the networks' and the not-listed row's lines span x 20..459; the not-listed
    row is the last row and its group starts 24 px under the networks'; the header title `x1 == 20` and no back.
    Light check (Focus 3): pixel (240, 200) is `kColorBackground` and (240, 31) is `kColorSeparator`, and when
    `SIM_LIGHT=1` those are `#FFFFFF` and `#80CEDF` (the same pair in `app`, in `sim_scenarios_app.cpp`).
  - `setup.long_name`: `extra_networks` = `"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"` (32 × W, locked, −50) and six more
    (`Nät 1` … `Nät 6`); the long name is one line ending in `…`, its `x2` ≤ the lock glyph's `x1` − 8; the column
    scrolls and its thumb's `x2 == 471`.
  - `setup.non_latin`: `extra_networks` = `"Café 網"` (locked); with the finger: tap the row, type `demo` / tap `123`
    / type `1234` (`WalkSteps::type_password`), tap the `join` key → HOME shows (`tab_home`).
  - `setup.joining`: `has_wifi = false`; tap `Grannen`, advance 1 000 ms: Grannen's row shows `wifi_joining` and no
    glyphs; tapping `Hemma` leaves the list up (no password page).
  - `setup.password`: the keyboard's `y2 == 479`; with the finger, type `demo` → `is_return_key_enabled` false; type
    `1234` → true; tap the `password` label (outside the field) → the keyboard still shows; tap SHOW → `HIDE`.
  - `setup.password.joining`: `has_wifi = false`; type the password, tap `join`, advance 1 000 ms: `wifi_joining`
    shows dim under the field, `is_return_key_enabled` false.
  - `setup.password.wrong` (Focus 4): type `wrongpass1`, tap `join`, advance 2 000 ms: the password page again (the
    header shows `Hemma`), the text area's text is `wrongpass1`, `wifi_wrong_password` is visible with its `y2` < the
    keyboard's `y1`, the field's border colour is `kColorWarn`, the keyboard's `y2 == 479` and its last row's
    `y2 == 471`, nothing overlaps the keyboard (`sim_tab_check`).
  - `setup.unusable`: as today (open `Grannen`, router down) plus: the header title is `Grannen` (`item`), the page
    title `CAN'T JOIN THE NETWORK` has `x1 == 20`, `try_again` is 440 wide at `x1 == 20`.
  - `setup.unusable.retry`: from `setup.unusable`, `set_router_down(false)` on `get_sim_radio()`, tap `try_again`,
    advance 2 000 ms → HOME shows.
  - `setup.5ghz`: tap `wifi_not_listed`: the header shows `BACK` and no title; `wifi_5ghz_detail` and `wifi_5ghz_fix`
    are left at x = 20, 16 px apart; no button; tap `back` → the list.
  - `app_states` (safe start): title `x1 == 20`, `safe_start_retry` 440 wide.
  All existing setup scenarios keep passing; `setup.offline` still ends on HOME (Focus 6).
- [ ] **Step 2: Run** `firmware/tools/sim.sh shots` → FAIL on the new checks.
- [ ] **Step 3: Implement** the pages, `make_page`, safe start, the demo radio and the sim helpers; delete the copy
  rows nothing uses now (`wifi_cant_join`, `choose_network`; grep first).
- [ ] **Step 4: Run** `firmware/tools/test-host.sh`, `firmware/tools/sim.sh shots`, `SIM_LIGHT=1
  firmware/tools/sim.sh shots` → 0 failed; `firmware/tools/sim.sh walk setup.join` → ok; look at every `setup*.png`,
  `app.png` and `app_states.png` in both modes (Read tool) next to `Keyboard.dc.html` and `Pairing.dc.html`.
- [ ] **Step 5: Commit** `feat: setup pages and safe start from the mockups`.

### Task 10: On the board and the docs

**Files:**
- Modify: `docs/DEVELOPMENT.md`, `docs/RESUME.md`

- [ ] **Step 1: Run** `firmware/tools/device.sh build` → ok; report font bytes (Task 1's command) and free % vs
  Task 1's.
- [ ] **Step 2:** Commit first (clean tree), then on the board (direct, owner allowed):
  `ESPPORT=/dev/cu.usbserial-16 firmware/tools/device.sh flash` and `… monitor 60` → the boot heading in the log,
  joins the saved network, `app: home`, no crash, no network name in the log. No serial commands (the owner may be at
  the board). Only `/dev/cu.usbserial-16`; if it is gone, stop and report.
- [ ] **Step 3:** Update `docs/DEVELOPMENT.md` (fonts: Saira instances, `freeze_tnum.py`, `fix_font_metrics.py`;
  light shots; the new setup scenarios) and `docs/RESUME.md` ("owner look: the board's frame and setup pages vs the
  mockups; the refused-password and TRY AGAIN paths").
- [ ] **Step 4: Commit** `docs: firmware look on the board`.
