# Review: plan 3a firmware look (2026-12-24)

Reviewed: `2026-12-24-firmware-look.md` against its map, `DESIGN-LANGUAGE.md`, the mockups (Home, Settings, Keyboard,
Pairing) and the code on `main` (78f83fd). Paths are relative to `firmware/` unless they start with `docs/`.
Counts: 4 blocker, 16 important, 14 minor.

Checked and right (no finding): every palette value and opaque blend in Global Constraints (recomputed from the
mockups' `c` rgba over bg); type scale sizes, weights and whole-px tracking (12·0.14 → 2, 15·0.12 → 2, 28·0.04 → 1);
keyboard 4·52 + 3·4 + 8 = 228; status 32; tab 56; Material Symbols Rounded has axes `FILL 0–1`, `wght 100–700`,
`opsz 20–48`, so `FILL=0 wght=300 opsz=20` is a valid instance; Saira lacks exactly `● ⇧ ⌫ ✓ ★ ☆` and has every other
symbol the plan lists; the plan's Saira sha256 is the file at google/fonts (see 31).

## Blockers

### 1. Task 1 deletes `glance`, which holds the spinner and the Wi-Fi row's lock and signal (blocker)
- **Where:** Task 1, Files: "Delete … `glance`" and the `icons.h` keep list ("Lock, signal glyphs, … Back").
- **Evidence:** `components/ui_kit/src/ui/glance.cpp:328` `make_spinner` (used by `setup/src/ui/wifi_list.cpp:38`,
  `wifi_password.cpp:50`), `:358` `add_wifi_row_icons` (used by `wifi_list.cpp:30,63`), drawn with `draw_lock`
  `:138` and `draw_fan`/`draw_fan_parts` `:50-83`. `icons.h` has no lock, signal or back glyph: the lock and the fan are
  drawn, and the back chevron is `widget_internal.cpp:109` `make_chevron`. The plan keeps "spinner" but deletes its file.
- **Fix (replace the `glance` item in Task 1's delete list):** "`glance.cpp`: move `make_spinner` + `turn_spinner`
  into a new `ui_kit/src/ui/spinner.cpp`, and `add_wifi_row_icons` + `draw_lock` + `draw_fan` + `draw_fan_parts` +
  their constants into a new `ui_kit/src/ui/wifi_icons.cpp`; then delete the rest of `glance.cpp` (`make_time_ring`,
  `make_time_bar`, `update_time_*`, `make_animated_wifi`, `make_joining_wifi_line`, `make_logo`, `get_label_ink`,
  `centre_ring_block`, `make_route_wrap`, `set_animations_paused`) and their declarations in `widgets.h`." In the
  `icons.h` keep list replace "Lock, signal glyphs, … Back" with "(the lock, the signal fan and the back chevron are
  drawn, not glyphs)".

### 2. Upper-casing at Task 3 breaks every sim lookup by copy text, so Task 3 Step 4 cannot pass (blocker)
- **Where:** Task 3, Interfaces ("for `label` and `button`, upper-case the text") and Step 4 ("`sim.sh shots` → 0 failed").
- **Evidence:** the scenarios look text up by the copy row's own case: `sim/scenarios/sim_scenarios_setup.cpp:39,84`
  (`wifi_choose` "Choose your network", shown by `make_section_header` in `Role::caption` → `label`,
  `grouped_list.cpp:117`), `:51,87` (`join` "Join": a `Role::button` label and `tap_key` on the return key),
  `:62` (`choose_network`); `sim_scenarios_app_states.cpp:12-14` (`safe_start_retry` "Start again", a button).
  The lookup compares exactly: `components/app/src/ui/find_label.cpp:36,42` and `keyboard.cpp:417`
  (`get_keyboard_key_centre`). The serial `tap` command goes through the same `find_label`.
- **Fix (add to Task 3):** Files: "Modify `components/app/src/ui/find_label.cpp`: a label, span line or key matches
  when its text equals `text` or `ui_kit::to_upper_latin1(text)` (one place; covers the sim and the serial `tap`)."
  Step 4: "the existing `setup*` and `app_states` scenarios pass unchanged (their `word(CopyId::…)` lookups find the
  upper-cased labels through `find_label`)."

### 3. Task 4's space key: the test, the typing and the sim §4 check contradict each other (blocker)
- **Where:** Task 4, Interfaces ("`SPACE` dim"), Step 1 ("the space key's text is `"SPACE"`"), Step 3
  (`sim_layout_check.cpp` "finds the space key by its id/tag").
- **Evidence:** the key's text is what it types: `keyboard.cpp:181` `lv_textarea_add_text(state->textarea, key_text)`,
  and `keyboard_keys.cpp:62` keeps the capitals after `kKeySpace`; a map text `"SPACE"` types the word into a password.
  `sim_layout_check.cpp:421-440` fails unless the space key is centred within `kTolerancePx = 1` (`:28`), but the
  Keyboard mockup's bottom row is `1.5fr 5fr 2.5fr` (Keyboard.dc.html, `rows` last entry): the space centre sits about
  25 px left of the middle. Buttonmatrix keys have no tag or id other than their index. "SPACE" is a word on screen
  but would not come from the copy table (CLAUDE.md rule). The plan also never gives the row widths; the width arrays
  `keyboard.cpp:46-74` must match the maps or `show_page` asserts (`:140-142`).
- **Fix (Task 4):**
  - Interfaces: "`kKeySpace` stays `" "` (it types a space; `get_page_after_key` and the sim lookup are unchanged).
    `draw_key` draws the space key's label as the copy row `key_space` (new: `COPY(key_space, "Space", "Space",
    "Space")`), upper-cased, `Role::button`'s font and tracking, `secondary_label` colour."
  - Interfaces: "Key widths in buttonmatrix units (gaps 4 px are fixed): row 1 ten letters × 2; row 2 hidden 1, nine
    letters × 2, hidden 1 (≈ the mockup's 24 px side pad); row 3 shift 3, seven letters × 2, delete 3; row 4 `123`/`ABC`
    3, space 10, return 5 (the mockup's 1.5 : 5 : 2.5). Digits/symbols row 3: page key 3, five keys × 2, delete 3.
    Update `kLetterPageCtrl`/`kSignPageCtrl` (`keyboard.cpp:59-74`) with the maps."
  - Step 1: replace "the space key's text is `"SPACE"`" with "the bottom row is `{"123", kKeySpace, kKeyReturn}` and
    `kKeySpace == " "`".
  - Step 3: replace the `sim_layout_check.cpp` sentence with "§4 (`sim_layout_check.cpp:394-440`): keep finding the
    space key by its text `" "`; replace the centring rule with: the space key's left edge is the page key's right
    edge + 4 and its width is 10/18 of (keyboard width − 16 − 8) ± 2 px (the mockup's 1.5 : 5 : 2.5 row)."

### 4. `tabular_digits.py` refuses a font with kerning, so "run it on every text font" fails (blocker)
- **Where:** Task 3, Step 3 ("convert with `lv_font_conv --bpp 4`, run `tabular_digits.py` on every text font").
- **Evidence:** `tools/tabular_digits.py` `make_tabular`: `if "kern_dsc = NULL" not in text: raise SystemExit("…the font
  has kerning; make it with --no-kerning")`. lv_font_conv writes kerning by default. Making every Saira text font
  with `--no-kerning` drops kerning from all text ("AV", "To", "Wi"). Saira has a `tnum` feature in GSUB (map §4) that
  lv_font_conv 1.5.3 cannot apply.
- **Fix (Task 3 Step 3, replace the `tabular_digits.py` clause):** "after instancing, freeze Saira's `tnum` into each
  static instance: a small fontTools step in `make_fonts.sh` (or `tools/freeze_tnum.py`) points the cmap entries
  U+0030–U+0039 at the `tnum` single substitutes from GSUB; keep kerning on. `tabular_digits.py` is then not run on the
  Saira fonts (it stays for nothing else after Task 1: delete it with its `make_fonts.sh` call). Check in
  `check_glyphs.py`: every text font's 0–9 have one advance width."

## Important

### 5. No single place sets label text: upper-casing has to be applied at about ten call sites (important)
- **Where:** Task 3, Interfaces ("role styles … upper-case the text through `to_upper_latin1`").
- **Evidence:** LVGL has no text-transform style. Text reaches labels through `roles.cpp:141-146` `make_label`,
  `:585-591` `set_text`, `:546-552` `internal::set_cut_text` and `:554-560` `attach_cut` (they re-fit `*whole`, the
  original text), `in_place.cpp:11-16` `update_text` (deleted in Task 1 with `in_place`), `text_line.cpp:83-130`
  `add_span`/`lay_out` (the status clock and list sublines are span lines), `password_field.cpp:65-66` (SHOW/HIDE toggle
  calls `lv_label_set_text` directly), and `keyboard.cpp:143-146` (the return key's word goes into the map). Widths are
  measured on the raw text: `roles.cpp:398-401` `text_width`, `:417-425` `count_lines`, `:427-451` `fit_lines`,
  `text_line.cpp:19-32`.
- **Fix (Task 3 Interfaces, replace the upper-casing sentence):** "`roles.cpp` gets one helper
  `std::string shown_text(Role, std::string_view)` (upper-cased for `label`, `button` and `title`, see 18; as given
  otherwise). Call it in `make_label`, `set_text`, `set_cut_text`/`attach_cut` (store the shown text as `*whole`),
  `text_line`'s `add_span`, `lay_out` and `update_text_line`, and in `text_width`, `count_lines`, `fit_lines`;
  `password_field.cpp:65-66` calls `ui_kit::set_text` instead of `lv_label_set_text`; `keyboard.cpp` upper-cases
  `return_key.word` when it builds the map. Files: add `ui_kit/src/ui/text_line.cpp`, `password_field.cpp`,
  `keyboard.cpp`."

### 6. Task 2's test cannot compile on the host, and its fallback is not specified (important)
- **Where:** Task 2, Step 1 (the "if `tokens.h` includes LVGL, split…" clause).
- **Evidence:** `ui_kit/include/ui_kit/tokens.h:16` `#include "lvgl.h"`; `Palette` fields are `lv_color_t`
  (`:32-67`), so `kDarkPalette.background == 0x0B1016` does not compile; host tests have no LVGL
  (`tests/host/CMakeLists.txt:31-35`). A new header holding `kMargin` fails `check_roles.py` unless exempted
  (`tools/check_roles.py:25-26` `EXEMPT_FILES`, BANNED `kMargin` `:32`).
- **Fix (Task 2, replace the clause and the test's subject):** "Create `ui_kit/include/ui_kit/palette.h` (no LVGL):
  `struct PaletteRgb { uint32_t background, label, secondary_label, separator, accent, accent_text, accent_fill, warn,
  off; }`, `inline constexpr PaletteRgb kDarkRgb{…}, kLightRgb{…}`, and the metrics `kMargin`, `kRadius`,
  `kSmallRadius`, `kButtonHeight`. `tokens.h` includes it and builds `kDarkPalette`/`kLightPalette` with `to_color`.
  Add `palette.h` to `EXEMPT_FILES` in `tools/check_roles.py`. `tokens_test.cpp` tests `kDarkRgb`/`kLightRgb` and the
  metrics."

### 7. Task 3's role remap collides with existing names and leaves roles unmapped (important)
- **Where:** Task 3, Interfaces ("old names map: caption→label, quiet→body dim, body→item, heading→title, big_value→readout").
- **Evidence:** the old `Role::title` (nav title, Inter SemiBold 20/26, `roles.cpp:37-39`, used `nav_bar.cpp:91-96`,
  11 uses) and old `Role::body` (20/26, 40 uses) keep their names but change meaning: a rename in the wrong order
  turns every nav title into 28 px upper case and every list title into 16 px. Unmapped after Task 1: `date_line`
  (`nav_bar.cpp:62`, status clock), `trip_strip`, `countdown_word`, `quiet`'s colour. Files that switch on roles and
  are not in Task 3's list: `ui_kit/src/ui/text_line.cpp:34-76` (a second font/letter-space map),
  `sim/sim_layout_check.cpp:36-55,364-365`, `sim/scenarios/sim_scenarios_ui_kit.cpp:43-58` (the type gallery Step 4
  looks at), `components/app/src/ui/safe_start.cpp:22`, `setup/src/ui/*.cpp`, `setup/include/setup/setup_parts.h`.
- **Fix (Task 3 Interfaces, replace the mapping):** "Rename in this order: old `title` → `item`; old `body` → `item`;
  `date_line` → `label` (status clock, `Tone::label`); `quiet` and `countdown_word` → `body` with
  `RoleColor::secondary`; `caption` → `label`; `heading` → `title`; `big_value` → `readout`; delete `trip_strip`. The
  new enum is exactly `label, body, item, button, title, readout`. `text_line.cpp` drops its own `get_font`/
  `get_letter_space` and uses the role map (expose `internal::get_role_font/get_role_letter_space` from `roles.cpp`)."
  Files: add the files listed in the evidence. Step 4: "`ui_kit.type` shows one line per role: label, body, item,
  button, title, readout (`07:42 1 / 2`)."

### 8. `fix_font_metrics.py`'s baseline is stated from the top, but `.base_line` is measured from the bottom (important)
- **Where:** Task 3, Step 3 ("baseline = `(box − 1.574·size)/2 + 1.135·size`, rounded").
- **Evidence:** LVGL's `base_line` is the distance from the line's bottom to the baseline (used so in
  `sim_layout_check.cpp:198-201`, `:551`). The map gives the formula as "baseline from top … 12 px/16 box → 12,
  base_line 4"; the plan drops "from top".
- **Fix (Task 3 Step 3):** "`.line_height = box`; `.base_line = box − round((box − 1.574·size)/2 + 1.135·size)`:
  label 16/4, button 20/5, body 22/5, item 26/6, title 32/6, readout 44/7. Run it after `fix_font_cmaps.py`;
  `apply_role` then gets leading 0 and pad 0, so §1 holds."

### 9. `font_icon_large` disappears in Task 3 while two screens still call `icon_large` (important)
- **Where:** Task 3, Interfaces (three icon fonts: `font_icon`, `font_icon_tab`, `font_icon_small`); Task 6 (no big
  icon on can't-join).
- **Evidence:** `roles.cpp:671` `icon_large` uses `font_icon_large`; callers `setup/src/ui/wifi_unusable.cpp:27`
  and `components/app/src/ui/safe_start.cpp:20` (the safe start screen, scenario `app_states`). No task restyles
  safe start.
- **Fix:** Task 3 Interfaces: "delete `icon_large` and `font_icon_large`; `wifi_unusable.cpp:27` and
  `safe_start.cpp:20` drop their icon now (Task 6 restyles the can't-join page)." Task 6: add
  `components/app/src/ui/safe_start.cpp` to Files: "safe start uses the can't-join layout: title `safe_start`,
  12 px, body `safe_start_detail`, 24 px, primary button `safe_start_retry`."

### 10. The 5 GHz page's title is wrong in Task 6 (important)
- **Where:** Task 6, Interfaces ("5 GHz page (same layout): title `wifi_cant_join`").
- **Evidence:** `wifi_cant_join` is "Can't join {0}" and the 5 GHz page has no network (it opens from the "Don't see
  your network?" row); today's title is `wifi_not_listed` (`setup/src/ui/wifi_unusable.cpp:21`). Task 6's list layout
  also never mentions that row (`wifi_list.cpp:67-69`).
- **Fix (Task 6):** "5 GHz page: title `wifi_not_listed`, body `wifi_5ghz_detail`, 12 px, `wifi_5ghz_fix` (`body`,
  dim)." Network list: add "after the networks, 24 px, one outlined row `wifi_not_listed` with a chevron."

### 11. Task 6's new scenarios need networks the demo radio does not have (important)
- **Where:** Task 6, Step 1 (`setup.long_name`, `setup.non_latin`) and Files.
- **Evidence:** `components/demo/src/service/demo_wifi_radio.cpp:14-16` scans three fixed networks; `DemoWifiRadio`
  (`demo/include/demo/demo_wifi_radio.h:17-40`) has no way to add one; the existing `setup` scenario asserts the
  three.
- **Fix (Task 6 Files and Step 1):** "Modify `components/demo/include/demo/demo_wifi_radio.h` + `src/service/
  demo_wifi_radio.cpp`: `void add_network(std::string ssid, int32_t rssi, bool is_locked)` (scanned after the three).
  `setup.long_name` adds `"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"` (32 × W, the widest Latin letter, so it must cut);
  `setup.non_latin` adds `"Café 網"`, locked, password `kDemoWifiPassword`."

### 12. Setup code cannot express the 12 px gaps without a new spacing role (important)
- **Where:** Task 6 ("12 px under the header", "title …, 12 px, …"), Task 2 (spacing).
- **Evidence:** `Gap` has 0/4/8/16/24/32 only (`roles.h:64-76`, `roles.cpp:307-327`); `check_roles.py` bans raw
  padding and `kSpace12` in `components/setup` (`:30-31,40-41`). DL spacing steps include 12 (DL:87, 89).
- **Fix (Task 2 Interfaces):** "Add `Gap::under_header` = 12 (a page header to the first label; a title to its body;
  a divider's sides) to `roles.h`/`roles.cpp`; `Inset::screen` = 20 and `Inset::card` stays 20."

### 13. Task 5's state word breaks `update_frame` and `get_frame_key` (important)
- **Where:** Task 5, Interfaces ("`update_frame` sets the clock text as today").
- **Evidence:** `components/app_shell/src/ui/frame.cpp:83-90` returns false unless the status bar has exactly 0 or 1
  children (0 = no clock); `get_frame_key` `:77-81` keys on the clock's presence. A right-hand state word makes the
  count 1 without a clock and 2 with one, so the frame is rebuilt on every update or the clock never updates.
- **Fix (Task 5 Interfaces):** "The status bar always has two children: child 0 the clock (an empty `text_line` while
  the clock is not set, so the state word stays right), child 1 the state word. `update_frame` updates child 0's
  parts and never compares the child count; `get_frame_key` drops the clock flag. The bar is a flex row with
  `LV_FLEX_ALIGN_SPACE_BETWEEN` (no `place_in_bar middle`, `nav_bar.cpp:63`)."

### 14. Which setup pages get the status bar, and with what clock, is undecided (important)
- **Where:** Task 6, Interfaces ("Network list: status bar; …"), Review Focus 4.
- **Evidence:** setup pages are built by `ui_kit::make_page` (`page.cpp:9-39`) and `wifi_password.cpp:17-20`, with no
  status line; their views carry no clock (`setup/include/setup/setup_views.h:28-40,49-64`). Before the first join
  there is no time. The Keyboard and Pairing mockups show the status bar on every page.
- **Fix (Task 6 Interfaces):** "Every setup page (list, password, can't-join, 5 GHz) starts with the Task 5 status
  bar: no clock (setup runs before the time is known), state word `status_not_paired`. Do it once in
  `make_setup_page` (`setup_parts.cpp:48-52`) and in `open_wifi_password`." Focus 4's budget then is 32 + 56 + 12 +
  16 + 4 + 48 + 8 + 22 + 228 = 426 ≤ 480.

### 15. List rows keep their 20 px inner inset, so row text sits at x = 40, not 20 (important)
- **Where:** Task 4, Interfaces (list rows); Task 6 (outlined rows).
- **Evidence:** `grouped_list.cpp:56` `set_inset_sides(row, Inset::card)` inside a page column already inset by
  `Inset::screen` (`page.cpp`, `screen.cpp`); the separator starts at the text, not the row edge (`:34-38`). Settings
  mockup: rows span the 20..460 content with the label at x = 20 and the chevron button `margin-right: −8`.
- **Fix (Task 4 Interfaces, add):** "Rows have no side inset: the title starts at x = 20, the right glyphs end at
  x = 460; the line under each row and over the group spans the row's full width (20..460). `make_grouped_list` drops
  its fill, radius, `clip_corner` and `set_card_shadow` (`grouped_list.cpp:150-154`)."

### 16. The password page's JOIN button: kept or removed is not said (important)
- **Where:** Task 6, Interfaces (password page).
- **Evidence:** today a filled JOIN button sits under the field besides the keyboard's return key
  (`wifi_password.cpp:54-69`); DL "Keyboard": "No separate done button"; the Keyboard mockup has none. Keeping it
  costs 48 + 16 px of Focus 4's budget.
- **Fix (Task 6 Interfaces, password page):** "No JOIN button under the field (DL Keyboard): the return key `JOIN` is
  the only join; with the keyboard hidden, a tap on the field brings it back (as today). Delete the button and its
  `set_button_enabled` handler (`wifi_password.cpp:54-69`)."

### 17. ⇧ and ⌫: the plan does not say how a one-font button matrix draws them (important)
- **Where:** Task 3 ("Glyphs Saira lacks (`● ⇧ ⌫ ✓`) come from the icon font or are drawn"), Task 4 (keyboard).
- **Evidence:** the matrix has one item font (`keyboard.cpp:342`); the map texts `"⇧"`, `"⌫"` are the keys' identities
  (`keyboard_keys.h:18-19`, `keyboard.cpp:177-178,234`). Today `●` and `✓` are used only by deleted commute code
  (`line_badge.cpp`) and the check icon is a glyph (`kIconCheck`), so ⇧ ⌫ are the only live cases.
- **Fix (Task 4 Interfaces):** "Map texts stay `⇧`/`⌫`. `draw_key` swaps the label's font to `font_icon` (22 px) and
  its text to `kIconShift` (Material `shift`, U+E5F2) or `kIconBackspace` (`backspace`, U+E14A), centred as
  `use_word_font` does. Task 3 adds both to `icons.h` (and `kIconChevronLeft` `chevron_left` U+E5CB for the back
  button); drop `⇧ ⌫ ● ✓ ★ ☆` from `latin_symbol_ranges` (`make_fonts.sh:57`) and `LATIN_EXTRA`
  (`check_glyphs.py`)."

### 18. Global Constraints say `title` is UPPER; Task 3 upper-cases only label and button (important)
- **Where:** Global Constraints (type scale: "title 28/32/300/+1/UPPER"), Task 3 Interfaces, Task 6 can't-join.
- **Evidence:** DL:75 `title` "UPPERCASE, 0.04em". The can't-join title is `wifi_cant_join` "Can't join {0}" with
  the network name inside; upper-casing would show `CAFÉ` for a network named `Café` (names are case-sensitive and
  "shown as given", `setup_views.h:6`).
- **Fix:** Task 3: "`title` upper-cases too (DL)." Task 6 can't-join page: "header `‹ BACK` + the network name
  (`Role::item`, as given, like the password page); title `wifi_cant_join_title` (new row `COPY(wifi_cant_join_title,
  "Can't join", "Can't join", "Can't join")`); `wifi_cant_join_unnamed` stays for no name." Review Focus 5: add
  "`title` too; a network name is never upper-cased."

### 19. Review Focus 5 is pinned only for the function, not on screen (important)
- **Where:** Review Focus 5; Task 3 Step 1.
- **Evidence:** `text_case_test` covers `to_upper_latin1`; nothing checks that every label/button/title on screen is
  upper-cased (finding 5 lists the paths that can miss it, e.g. `password_field.cpp:65`) or that the copy table is
  unchanged.
- **Fix (Task 3 Step 1, add):** "`sim_layout_check.cpp` new rule §8: every label tagged `label`, `button` or `title`
  has `text == to_upper_latin1(text)`; every other role's label is not touched (the setup list shows `Hemma`, not
  `HEMMA`). `copy_test.cpp`: `get_copy(CopyId::join, Language::en) == "Join"` and
  `get_copy(CopyId::wifi_choose, Language::en) == "Choose your network"`." Step 4: after toggling SHOW in
  `setup.password`, the toggle reads `HIDE`.

### 20. Upper-cased return-key word and SHOW/HIDE need the same lookup fix in the keyboard (important)
- **Where:** Task 4 Step 4, Task 6 Step 1 ("all existing setup scenarios keep passing").
- **Evidence:** `sim_scenarios_setup.cpp:87` `steps.tap_key(word(CopyId::join))` → `find_key_centre` →
  `get_keyboard_key_centre` compares the map text exactly (`keyboard.cpp:416-417`); after finding 5 the map holds
  `JOIN`.
- **Fix:** covered by finding 2's `find_label.cpp` change if it also passes `to_upper_latin1(text)` to
  `get_keyboard_key_centre`; say so in Task 3's Files line ("…and for keys").

## Minor

### 21. Light palette keeps a card shadow (minor)
- **Where:** Task 2.
- **Evidence:** `tokens.h:122` `kLightPalette.card_shadow_opa = 72`; `set_card_shadow` on every grouped list
  (`grouped_list.cpp:154`), `roles.cpp:784`. Mockups have no shadow (outline only).
- **Fix (Task 2 Step 3):** "delete `card_shadow_opa`, `knob_edge_opa` and `set_card_shadow` (no shadows on the device)."

### 22. No `Tone` for warn text (minor)
- **Where:** Task 2 Interfaces; Task 6 ("error line in `warn`").
- **Evidence:** `roles.h:45-61` has `destructive`, `delayed`, `warning*` but no warn; `text_color` `roles.cpp:453-497`.
- **Fix (Task 2 Interfaces):** "`Tone` becomes `normal, quiet, label, accent, warn`; `accent` text uses
  `accent_text`; the commute tones go."

### 23. Tab mark sits under the bar's line instead of over it (minor)
- **Where:** Task 5 Interfaces ("2 px top mark overlaying the line").
- **Evidence:** the bar draws a 1 px top border (`tab_bar.cpp:56-58`); LVGL places children inside the border, so a
  tab's own 2 px top border lands below the line (3 px total). Mockup: `margin-top: -1px` (Home.dc.html:93).
- **Fix:** "The bar has no border; each tab draws its top edge: unselected 1 px `separator`, selected 2 px `accent`."

### 24. Off-by-one in Task 5's sim check (minor)
- **Where:** Task 5 Step 1 ("`NOT PAIRED` ends at x = 460").
- **Evidence:** LVGL areas are inclusive: the right margin's last pixel is x2 = 459.
- **Fix:** "its `x2` is 459 (±1 for the trimmed tracking)". Same for Task 6 "keyboard bottom at 472": write "the
  keyboard's `y2` is 479 and its last key row's `y2` is 471".

### 25. Focus 2 asks for "joins"; Task 6's test stops at "the password page opens" (minor)
- **Fix (Task 6 Step 1):** "`setup.non_latin`: tap the row, type `kDemoWifiPassword`, tap `JOIN`, HOME shows."

### 26. Focus 3 has no check that light colours are actually used (minor)
- **Fix (Task 6 Step 1):** "in `SIM_LIGHT=1` runs, `app` and `setup` assert the screen's bg pixel is `#FFFFFF` and
  the status bar's bottom line is `#80CEDF`."

### 27. Keyboard size is only looked at, not checked (minor)
- **Fix (Task 4 Step 1):** "a §5 size rule: the keyboard is 228 px tall, its keys 52, its bottom edge on the screen's."

### 28. `title` capitals with a cedilla overflow the 32 px box (minor)
- **Evidence:** Saira wght 300 `Ģ` yMin −271/1000 → 7.6 px below the baseline at 28 px; `base_line` 6 (finding 8).
  Every other glyph of 0x20–0x17F fits each role's box (measured: worst top `ĺ`/`Ů` 0.975–0.979 em, worst bottom
  `Ģ` −0.271…−0.297 em).
- **Fix (Task 3):** "`fix_font_metrics.py` prints each glyph whose box leaves the line box; accept `Ģ Ķ Ļ Ņ Ŗ` in
  `title` (1–2 px clipped)."

### 29. `keyboard_keys.cpp` line reference and dead search mode (minor)
- **Evidence:** `ÅÄÖ` are also in `kUpperMap` (`keyboard_keys.cpp:18-22`), not only `:9-15`; `KeyboardMode::search`
  is used only by `search_field`, deleted in Task 1.
- **Fix (Task 4 Files):** "`keyboard_keys.cpp:8-32`; delete `KeyboardMode::search`, `kSearchLettersMap`,
  `kSearchLettersCtrl` and the search tests (`keyboard_keys_test.cpp:38-93`)."

### 30. Routines tab icon (minor)
- **Evidence:** the mockup's routines icon is three bars with a short last (`M5 6h14M5 12h14M5 18h9`); `kIconRoutines`
  is `format_list_bulleted` U+E241 (bullets). Material `notes` U+E26C matches; the map's `E8D2`/`E896` are not those
  icons (`sort` is U+E164).
- **Fix (Task 3):** "`kIconRoutines` → `notes` U+E26C."

### 31. Saira's pinned URL (minor)
- **Evidence:** verified: `https://raw.githubusercontent.com/google/fonts/3cfea32a77637ada0e209f10d9f91e7ff9d2a32f/ofl/saira/Saira%5Bwdth,wght%5D.ttf`
  has sha256 `9d050fc5…1dde` (the plan's); other `font_deps.txt` lines pin a commit too.
- **Fix (Task 3 Files):** put that URL in the `font_deps.txt` line.

### 32. Task 1 Step 1's command is elided (minor)
- **Fix:** "`python3 - build/idf/sibyl_os.map`… sum the `.rodata` sizes of every `font_*.c.obj`" or name
  `idf.py size-files | grep fonts/`; say which.

### 33. Password field details are ambiguous (minor)
- **Where:** Task 6 ("label `Password` …, the password field with `SHOW`/`HIDE` as a secondary text button right").
- **Fix:** "The field has no placeholder (the label above says it; drop the placeholder argument). `SHOW`/`HIDE` is
  text only (`Role::button`, `secondary_label`), inside the field at its right end, 48 px touch, no outline."

### 34. Long lists have no scroll cue (minor)
- **Evidence:** `screen.cpp:32` scrollbars off; mockup Settings: 2 px bar, `off` colour, 8 px from the right.
- **Fix (Task 4, optional):** "scroll columns show a 2 px `off` scrollbar 8 px from the right while scrolling."

## Review Focus coverage

| Focus | Pinned by | Gap |
| --- | --- | --- |
| 1 long name | Task 6 `setup.long_name` | needs the demo network (11) and a name that must cut (11) |
| 2 non-Latin name | Task 6 `setup.non_latin` | stops before joining (25) |
| 3 light | `SIM_LIGHT=1` runs in Tasks 2, 4, 5, 6 | nothing asserts light colours (26); light shadow (21) |
| 4 wrong password | Task 6 `setup.password.wrong` | ambiguous "472" (24); budget depends on 14 and 16 |
| 5 upper-casing | Task 3 `text_case_test` | not checked on screen or for the copy table (19); title (18) |
