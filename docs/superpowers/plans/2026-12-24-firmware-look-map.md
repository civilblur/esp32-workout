# Plan 3a research map: firmware look (2026-12-24)

Read-only research. Paths relative to `/Users/caw/git/esp32-workout`; `fw/` = `firmware/`, `uk/` = `firmware/components/ui_kit`.
Mockups in `docs/mockups/project/*.dc.html` (480×480 device). The shared tokens are NOT a shared file: every `.dc.html`
repeats one `c` object in `renderVals()` (`const c = dark ? {…} : {…}`; identical in Home, Settings, Keyboard, Pairing). `LightHome` and
`LightSettings` only `<dc-import … theme="light">` the dark file, so light = same layout, other `c`.

## 1. Mockup look facts

### 1.1 Colours (`c`, verbatim from Home/Settings/Keyboard/Pairing)

| name | dark | light | use |
|---|---|---|---|
| bg | `#0B1016` | `#FFFFFF` | screen, card inner fill, key fill none |
| fg | `#F2F5F7` | `#0A0A0A` | text, clock |
| dim | rgba(242,245,247,**0.62**) | rgba(10,10,10,**0.62**) | labels, values, unselected tab, chevrons |
| line | rgba(95,212,230,0.3) | rgba(0,157,191,0.5) | every 1 px line/outline |
| accent | `#5FD4E6` | `#009DBF` | marks, selected outline, caret, running dot |
| accentText | `#5FD4E6` | `#00809C` | accent text (selected tab, THIS WEEK number, B1) |
| accentFill | rgba(95,212,230,0.12) | rgba(0,157,191,0.12) | primary button, selected segment, active key |
| warn | `#E6B35F` | `#9A6417` | HEADS-UP, wrong code border/text |
| off | rgba(242,245,247,0.22) | rgba(10,10,10,0.22) | scrollbar thumb (2 px) |
| heat faint / past / this week | white 0.12 / white 0.5 / accent | black 0.08 / black 0.78 / accent | 10 px squares |

Opaque blends on the panel (no alpha on the device; computed): dark dim `#9A9EA2` (7.1:1 on bg), line `#244B54`,
accentFill `#15282F`, off `#3E4248`, faint `#272B31`, past `#7E8286`; light dim `#676767` (5.7:1), line `#80CEDF`,
accentFill `#E0F3F7`, off `#C9C9C9`, faint `#EBEBEB`, past `#404040`. Dim text on accentFill: 5.7:1 (dark).
**Conflicts DESIGN-LANGUAGE ↔ mockups:** dim 55 % (DL:30) vs 0.62 (mockups; BRIEF "copy `c` verbatim", contrast ≥ 4.5);
light warn `#B7791F` (DL:31, 3.6:1 on white) vs `#9A6417` (mockups, 5.0:1); BRIEF says nav "54", DL and mockups 56.
Recommend: mockups win (dim 0.62, warn `#9A6417`). No pressed/hover state exists in any mockup: choose accentFill as pressed fill.
No red anywhere: destructive/error = `warn`.

### 1.2 Type (Home.dc.html line ~13 `font-family: Saira, sans-serif`; Google Fonts link Saira 300/400/500/600 + Noto Sans JP 300/400)
Display font **Saira** (variable, wght + wdth axes), wdth 100. Used weights: 300, 400, 500. Scale = DL "Type scale" (only these):

| style | px/line/weight | tracking, case | seen in |
|---|---|---|---|
| label | 12 / 16 / 500 | 0.14em UPPER, dim | section labels, status bar, tab labels, "THIS WEEK" |
| body | 16 / 22 / 400 | 0 | subtitles (dim), settings row label/value, hints, error line |
| item | 20 / 26 / 400 | 0 | list row title, keyboard letters, text field text, header title |
| button | 15 / – / 500 | 0.12em UPPER | buttons (48 px), segmented (42 px), word keys (DONE, 123, SPACE) |
| title | 28 / 32 / 300 | 0.04em UPPER | card title; also pairing digits and keypad digits (28/32/300 tabular) |
| readout | 44 / 44 / 300 | tabular | THIS WEEK `1`, LAST SESSION `2`; unit 16/400 dim baseline |
| hero | 96 / 300 | tabular | later screens (not in the five files) |

Tabular digits everywhere numbers appear (`font-variant-numeric: tabular-nums`). No Japanese glyph appears in any of
the 7 files or in any non-Web mockup (grep: none). BRIEF rule 3: Japanese tags only on section headers (`NEXT 次`,
DL sketch also `WEEK 週`, `LAST 前回`, `ROUTINE ルーティン`), never on buttons/readouts. The frame/settings need none.
About row text: `About SIBYL SYSTEM OS, version 1.0.0` (aria) and value `V1.0.0`.

### 1.3 Status bar (every file, first child)
32 px tall, border-bottom 1 px `line`, padding 0 20 px, flex space-between, label style (12/16/500/0.14em, dim).
Left: clock `07:42` tabular, colour **fg** (not dim). Right: `SYNCED` (Pairing: `NOT PAIRED`), dim. While a session
runs (Home `session` prop): in the middle a 44 px-tall button (margin −6 0, pad 0 12) accent text, 8 px accent dot
(r 4) + `ROUTINE B · B1`. No icons, no wifi glyph.

### 1.4 Tab bar (`<nav>`, Home/Settings/Routines)
56 px, border-top 1 px `line`, 5 equal columns, no dividers, no cut corners. Each tab: column, centred, gap 4; its own
`border-top: 2px solid mark; margin-top:-1px` (selected `accent`, others transparent: the 2 px mark overlays the bar line);
icon 20×20 stroke 1.5 outline (24 viewBox), label 12/16/500/0.14em. Selected colour accentText, unselected dim; no fill.
Order/labels: HOME, ROUTINES, STATS, MUSIC, SETTINGS. Icon paths: home `M4 11l8-7 8 7v9h-5v-6h-6v6H4z`; routines three bars
(`M5 6h14M5 12h14M5 18h9`); stats bars + baseline (`M4 20V10M10 20V4M16 20v-7M22 20H2`); music two note heads + beam;
settings tune sliders (`M4 7h10M18 7h2M4 17h4M12 17h8M16 5v4M10 15v4`).

### 1.5 Content, rows, cards, buttons
- Content padding 12 20 8 (Home), 12 20 24 (Settings list; sections gap 20). Screen margin 20 px; spacing steps 4/8/12/16/24/32.
- Settings section: label (12/500 dim), 4 px, then rows between 1 px `line` lines (top border on the group, bottom border per row).
  Row 56 px, `border-bottom`, gap 12, **no card fill, no radius**. Label 16/400 fg left; value 16 dim right + chevron 16 px
  stroke 1.5 (`M9 5l7 7-7 7`) in a 54 px tall button, margin-right −8. Routines rows: 76 min height, pad 12 0, icon 48, title 20/400,
  sub 16 dim, right `LAST DONE` label + 16 value, chevron `M9 6l6 6-6 6`.
- Stepper row: grid 44 / 76 / 44 px, gap 4, − and + buttons 44×44, 1 px `line` outline, no fill, glyph stroke 1.5.
- Segmented (DARK|LIGHT): 1 px `line` outline, buttons 42 px tall, min-w 64, pad 0 12, 15/500/0.12em; selected bg accentFill + accentText, other dim.
- Scrollbar: 2 px wide, right 8 px, `off`, thumb height = visible²/total.
- **Cut-corner card** (Home card): outer `line` fill, 1 px pad, `clip-path: polygon(0 0, calc(100% - 16px) 0, 100% 16px, 100% 100%, 0 100%)`;
  inner `bg`, same clip with 15 px; pad 12 16. Only the top-right corner is cut. Only Home uses it; buttons are plain rectangles.
- Buttons: 48 px tall, pad 0 16, 1 px outline `line` (secondary, text fg) or 1 px `accent` + accentFill + accentText (primary), 15/500/0.12em, radius 0.
  Header text buttons (Pairing `SET ADDRESS`) 44 px tall, outline `line`.
- Header bar (Keyboard, Pairing): 56 px, border-bottom 1 px `line`, pad 0 20 0 8; back = `‹` chevron 20 px (`M15 5l-7 7 7 7`) + `BACK` 15/500 (Keyboard), or icon-only 48×48 + title 20/400 (Pairing).
- Layer frame (×, 56 px header, 12 px from edges): described in DL "Close or back"; no mockup among the 7 files.

### 1.6 Keyboard (Keyboard.dc.html)
Page: status 32 + header 56 + field (12 top pad, label 12/dim, 4 gap, field 48 px) then keys pinned bottom: padding 0 8 8, rows gap 4,
**key height 52, column gap 4**, 4 rows = 220 + 8 = 228 px. Key = 1 px outline `line`, **no fill, radius 0**; letters 20/400 fg;
word keys (`123`, `ABC`, `#+=`, `DONE`, `SPACE`) 15/500/0.12em; SPACE text dim; `DONE` = accent border + accentFill + accentText;
shift/delete icon keys 22 px stroke icons (shift `M12 4l8 8h-4v8H8v-8H4z`, delete `M9 6h11v12H9l-6-6zM12 9l6 6M18 9l-6 6`); active shift = accent border + accentFill + accentText.
Rows: lower `10 / 9 (pad 24 each side) / 1.5fr+7+1.5fr / 1.5fr 5fr 2.5fr`; digits `1234567890`, `-/:;()$&@"`, `#+=` . , ? ! ' del; symbols `[]{}#%^*+=`, `_\|~<>£¥§•`, `123`… ; no å ä ö. Field: 1 px `accent` outline, 48 px, text 20/400, caret 2×24 accent.
Pairing keypad: 3 columns gap 8, 48 px outlined keys, digits 28/300 tabular; code boxes 52 px, 1 px border (dim typed, accent next, `line` empty, `warn` wrong), 28/300.

## 2. Current firmware state

- **Palette** `uk/include/ui_kit/tokens.h`: iOS system colours; `kDarkPalette` 70-99 (bg `#000000`, grouped `#1C1C1E`, accent `#0A84FF`), `kLightPalette` 101-130 (bg `#F2F2F7`, accent `#007AFF`), `kColor*` refs 143-173, extra fixed colours 175-210 (`kColorOnFill #FFF`, `kColorWarningFill #FFCC00`, `kLine*` transit colours 194-210, warm/cool/tint 187-190).
  Spacing 214-238: `kSpace2..64`, `kMargin=16` (228), `kMinTouchPx=48`, `kRowHeight=56` (234), `kBilingualRowHeight=72`, `kRadius=12` (236), `kSmallRadius=8`, `kSeparatorPx=1`.
- **Dark/light selection:** `set_appearance()` (tokens.h:137) is called only by `sim/sim_main.cpp:104` when `SIM_LIGHT=1`. The device never calls it: always dark. No setting yet (Settings THEME segmented is plan 3b). Palette is copied at set time; screens built earlier keep old colours (rebuild screen on switch).
- **Type** `type_tokens.h:38-47`: `kTypeFootnote 16/22`, `Body 20/26`, `Headline 20/26 SemiBold`, `Title2 26/34`, Countdown 64/56 (−2), CountdownLarge 140/108, icon 24/26/48. Roles (`roles.h`, `uk/src/ui/roles.cpp:36-75` `get_style`): title/trip_strip → headline, heading → title2, body/quiet/date_line/button → body 20/26, caption → footnote 16/22, big_value → countdown 64/50, + 7 commute-only roles (ring_*, row_*, big_countdown_value, compact_value, reading). Letter space always 0 except countdown. `text_color` roles.cpp:453; role colour map 78-98 (button → accent, quiet/caption → secondary).
- **Fonts** (`fw/tools/make_fonts.sh`, outputs `uk/src/ui/fonts/*.c`, 24 files, 8.6 MB source): Inter Regular/SemiBold/Bold from `build/fonts/inter-4.1.zip` (Latin 0x20-0x7E, 0xA0-0x17F + `–—·•●→←−…⇧⌫✓★☆”`), each with fallback `font_zh_*` from NotoSansHK-Regular/Medium (copy-table Chinese only); countdown fonts (Inter Bold digits, tabular via `tools/tabular_digits.py`); ring/row/word fonts; icon fonts Material Symbols Rounded FILL1 wght500 opsz24 (`font_icon 24`, `font_icon_tab 26`, `font_icon_large 48`); `font_art_fu_*` (福). No Saira in `font_deps.txt`. Image bytes (from `build/idf/sibyl_os.map`, rodata): total fonts 707 908 B; **zh fonts 366 466 B** (zh_title2 128 999, zh_headline 81 806, zh_body 80 612, zh_footnote 54 024, zh_ring_text 15 100, zh_ring_state 5 925); Latin Inter text 150 911 (title2 56 672, headline 35 280, body 33 597, footnote 25 362); countdown/ring/row 132 K; icons 58 380 (icon_large 36 120, icon_tab 11 797, icon 10 463); `montserrat_14` 14 909 (LVGL default, linked, unused by UI).
- **Status bar** `uk/src/ui/nav_bar.cpp:52-58` `make_status_line`: row, `size(status_bar)=40`+`under_bar` gap 8 = **48 px**, `Inset::screen` = 16 sides, no border line; clock `add_status_clock` 60-65 `Role::date_line` (20/26) **centred** (`place_in_bar middle`). Used by `fw/components/app_shell/src/ui/frame.cpp:39-40`; no right text, no running-session button, no sync state.
- **Frame** `frame.cpp:36-50`: column screen: status line, content (`stack between_cards`, grow 1, `Inset::screen` sides, edges paragraph/under_bar), tab bar. `get_frame_tab_bar` = child 2, `update_frame` child 0 (child indexes are load-bearing).
- **Tab bar** `uk/src/ui/tab_bar.cpp`: bar `Size::bar` 56 (72 if bilingual), `kColorBackground`, top border 1 px `kColorSeparator` (45-52); tab = column, icon (`font_icon_tab` 26 px Material filled via `get_tab_glyph_icon` 14-30, ids in `icons.h` `kIconHome E9B2, Routines E241, Stats E26B, Music E405, Settings E429`) above caption label (`Role::caption` 16/22 Inter), selected `Tone::accent` blue, others secondary; pressed = opa 40 %. No top mark, no letter-spacing. Labels come from `copy` `tab_*` rows (already UPPERCASE, `copy_table.inc:97-101`).
- **Lists** `grouped_list.cpp`: rows `Size::row` 56, card fill `kColorGroupedBackground` + `kRadius` 12 (150-152), **inset** separators drawn in `kColorSeparator` (30-47), chevron drawn line (`widget_internal.cpp:109` `make_chevron`, 20 px stroke 3), pressed `kColorPressed` (58). Title `Role::body` 20/26, value `Role::quiet`.
- **Buttons** `button.cpp:12-52`: `filled` = accent fill + white text, radius 12, min height 56 (`Size::row`), full width, text `Role::button` body 20/26; `plain`; `destructive` red. `set_button_enabled` 78-103 greys with `kColorFill`/`kColorTertiaryLabel`.
- **Segmented** `segmented.cpp:20-38`: pressed-grey track + `kColorSelectedFill` selected, radius 12, 48+inset tall. **Fields** `text_field.cpp:32-35`, `password_field.cpp:34-37`: `kColorGroupedBackground` fill, radius 12, 48 px; show/hide word button (58-70) `Role::button`.
- **Keyboard** `keyboard.cpp` (`lv_buttonmatrix`): `kKeyHeight=50` (28), row gap 8, col gap 4, `kPadHor 4`, `kKeyboardHeight` = 4·50+3·8+16 = **240** (31), key radius 6 (34); fills `kColorKey`/`KeySpecial` on `kColorKeyboard` bg (331-341); letters `font_title2` 26 (342); word keys `font_body` (188-191); return key = accent fill + white (204-214); shift active = white key (219-241). Mode `full`/`search`; key text from `uk/src/model/keyboard_keys.cpp` (lower rows 9-15 have **å ö ä**; space key text `" "`, digits/symbols pages iOS).
- **Setup views** (`fw/components/setup/src/ui/*.cpp`, driven by `fw/components/app/src/ui/setup_controller.cpp:132-239`): all built on `make_page`/`make_nav_bar` (`page.cpp`, nav_bar.cpp:80-108: 56 px bar, title centred `Role::title`, back = drawn blue chevron + body-size "Back" via `Role::button`, `kSideWidth 124`), footer with filled button; list = `make_grouped_list` + `add_list_row` + `add_wifi_row_icons` (+ lock/signal glyphs); password page `make_password_field` + filled Join button + `make_keyboard(full)`, error line icon `kIconError` caption; unusable page = centred `icon_large` Wi-Fi-off + heading (title2) + paragraph + filled button. Copy: `copy_table.inc:45-78` (`setup_wifi_title` etc., sv/zh_hk/en columns, setup uses `get_mode()` language mode).
- **Boot screen** `uk/src/ui/boot_screen.cpp:25-30`: plain `Role::heading` (Inter SemiBold 26, label colour) centred, text `SIBYL SYSTEM OS V<x.y.z>` (`model/boot_heading.cpp`), black bg. No mockup exists for boot, Wi-Fi list, password, can't-join pages: compose from mockup parts (header bar of Keyboard/Pairing, outlined rows of Settings, outlined buttons, 12/500 labels).
- **Cut corners / brackets:** none in firmware (`grep` cut/bracket: nothing). `art.cpp:80-95` shows `lv_draw_triangle`/`lv_draw_line` is usable in a draw event; sim `lv_conf.h` has the same LVGL 9.2 software renderer.

## 3. Gap table (mockup → now → change)

| area | mockup | firmware now | change (file:line) |
|---|---|---|---|
| **colours** | bg `#0B1016` | `#000000` | `tokens.h:71` `.background`; light `:102` → `#FFFFFF` |
| | fg `#F2F5F7` / `#0A0A0A` | `#FFFFFF` / `#000000` | `:74`, `:105` `.label` |
| | dim blend `#9A9EA2` / `#676767` | `#8E8E93` / `#6C6C70` | `:75`, `:106` `.secondary_label` |
| | accent `#5FD4E6` / mark `#009DBF`, text `#00809C` | `#0A84FF` / `#007AFF` | `:77`, `:108` `.accent`; **add `accent_text`** (palette field + `kColorAccentText`, then `text_color` roles.cpp:453 `Tone::accent`/`RoleColor::accent` use it) |
| | line `#244B54` / `#80CEDF` | separator `#38383A` / `#C6C6C8` | `:73`, `:104` `.separator` (rename ideally `line`) |
| | accentFill `#15282F` / `#E0F3F7` | none | new `.accent_fill` (primary button, segmented on, active key, pressed) |
| | warn `#E6B35F` / `#9A6417`; no red/green | red, green, orange, yellow set | map `kColorRed`→warn for errors; keep `kColorWarningFill` only if still used; drop commute colours `tokens.h:92-97,127-128,187-210` |
| | card/key/fill = none (outline only) | `grouped_background`, `fill`, `selected_fill`, `key`, `key_special`, `keyboard`, `chevron`, `tertiary` | set all to bg or line/accentFill so existing widgets read as outlines; delete unused fields afterwards |
| **fonts** | Saira 300/400/500 | Inter + Noto HK + Material | `make_fonts.sh`: instance Saira (see §4), new fonts `font_label/button/body/item/title/readout`; `fonts.h`, `type_tokens.h` |
| **type scale** | label 12/16·500·+0.14em, body 16/22, item 20/26, button 15·500·+0.12em, title 28/32·300·+0.04em, readout 44/44·300 | caption 16/22, body 20/26, title2 26/34, headline 20/26, countdown 64 | `roles.cpp:36-75` remap: caption→label 12/16 (+2 px), quiet/countdown_word→body 16/22 dim, body→item 20/26, button→button 15 (+2 px), heading→title 28/32 (+1 px), big_value→readout 44/44; **LVGL letter space is integer px** (1.68→2, 1.8→2, 1.12→1). Uppercase: copy rows are mixed-case except tabs/boot; add uppercase in copy rows or a role-level upper-casing (decide in plan) |
| | line boxes 16/22/26/32/44 | Role label box from font height | **Saira's natural line is 1.574 em** (hhea 1135/−439: 12→19, 16→25, 20→31.5, 28→44, 44→69) > the role boxes. `apply_role` roles.cpp:99-103 uses `leading = max(0, box − font_h)` so a taller font breaks `sim_layout_check` §1 (`height % line_box`). Fix: patch each generated font's `.line_height`/`.base_line` (as `fix_font_cmaps.py` does for cmaps; baseline from top = (box − 1.574 s)/2 + 1.135 s, e.g. 12 px/16 box → 12, base_line 4) |
| **spacing / metrics** | margin 20, rows 56, buttons 48, status 32, tab 56, key 52 | `kMargin 16`, `Inset::screen 16` (roles.cpp:329), `Inset::card` 20 | `roles.cpp:329-344` `Inset::screen`→20; `size(Size::status_bar)` roles.cpp:347 → 32 and drop the extra `under_bar` 8 in `make_status_line`; `kRadius` 12→0, `kKeyRadius` 6→0, `kSmallRadius` 8→0; `kSeparatorPx` stays 1; button height `Size::row` 56→`Size::touch` 48 (button.cpp:14) |
| **tab bar** | 2 px top mark accent/transparent overlays 1 px line; icon 20 stroke 1.5; label 12/500 +2 px; selected accentText / dim; no pressed opa | accent text colour only, 26 px filled icon, 16/22 label, `LV_OPA_40` pressed | `tab_bar.cpp:45-75`: add 2 px top border (`lv_obj_set_style_border_*` on tab, selected accent), `kTabIconPx` 26→20 (line 12), icon font see §4, label role `label`, pressed = accentFill bg; keep tab child order (sim finds tabs by label text, `sim_tab_check.cpp`, `app_tabs_test`) |
| **status bar** | 32 px, line under, clock left fg, `SYNCED`-style state right dim, running-session accent button middle | 48 px, no line, clock centred 20/26 | `nav_bar.cpp:52-65`: height 32 (`size(status_bar)`), `border_side BOTTOM` 1 px line, `Role::label` clock left (`fg` tone), add right slot; `frame.cpp:39-40,67-72` (`update_frame` expects 1 child, `get_frame_key`) need a state-word child and update path; new copy row(s) for the state word; sim checks `find_label_centre("09:41")` (`sim_scenarios_app.cpp:21`) |
| **list rows** | no card, top+bottom 1 px line, 56 px, full-width lines, value dim + thin chevron 16 px, section label above | card fill radius 12, inset separators, 20 px stroke-3 chevron, pressed grey | `grouped_list.cpp:150-152` no fill/radius + 1 px top border, `:30-47` full-width bottom line, `widget_internal.cpp:109-129` chevron stroke 1.5 height 16, row pressed `kColorPressed` (58) → accentFill |
| **buttons** | 48 px, 1 px outline `line` + fg text, or accent outline + accentFill + accentText; radius 0; 15/500 UPPER | filled accent + white text, r 12, min 56 | `button.cpp:12-52`: `filled`→accent border+accentFill+accentText, `plain`→line border + fg, `destructive`→warn; `set_button_enabled` 78-103 (disabled = dim on faint line); `kColorOnFill` use at `button.cpp`, `password_field.cpp`, `keyboard.cpp:214` |
| **segmented / fields** | outlined, selected accentFill; field 1 px accent outline, 20/400 | grey track, r 12 | `segmented.cpp:20-38`, `text_field.cpp:32-35`, `password_field.cpp:34-37` (also 58-70 show word) → outline, radius 0 |
| **keyboard** | key 52, gap 4, outlined, no fill, 20/400 letters, 15/500 word keys, DONE accent, SPACE labelled dim, no å ä ö, pad 8, height 228 | key 50, row gap 8, filled keys, 26 px letters, `" "` space, å ö ä, height 240 | `keyboard.cpp:27-37` (`kKeyHeight 52`, `kRowGap 4`, `kPadHor 8`, `kKeyboardHeight` = 4·52+3·4+8), `:331-344` (item border 1 px line, bg none, radius 0, font item 20), `:188-191` word font button 15, `:204-214` return = accent outline/accentFill/accentText, `:219-241` shift active = accent outline; `keyboard_keys.cpp:9-15` drop å ö ä (owner call, RESUME lists it) and `keyboard_keys_test.cpp` checks; space key label `SPACE` breaks `sim_layout_check.cpp:405-410` (finds space key by text `" "`) |
| **setup pages** | not mocked | iOS grouped lists, nav bar with centred title | `setup_parts.cpp:50-52` `make_setup_page`, `wifi_list.cpp`, `wifi_password.cpp:19-22,63-72`, `wifi_unusable.cpp:23-33`: switch to the Keyboard/Pairing header (56 px, ‹ BACK 15/500 left, title 20/400), label row `CHOOSE YOUR NETWORK`, outlined rows with lock/signal glyphs, outlined `JOIN` primary, wrong-password text in `warn` (Pairing `msg`), unusable page: title + body + outlined button, no big icon (or one 48 px line icon) |
| **boot screen** | none | Inter 26 heading centred on `#000` | `boot_screen.cpp:25-30`: bg now `#0B1016`; heading `title` 28/300 +1 px, optional 1 px cut-corner frame + dim `V1.1.0` label (`boot_heading.cpp` string is asserted by `boot_heading_test.cpp:5-6` and `DEVELOPMENT.md:64`) |
| **cut corner / brackets** | top-right 16 px diagonal on cards, line colour | none | new `ui_kit` widget `make_cut_card` (draw event: fill inner, draw 1 px outline polyline with 16 px diagonal); needed by Home in 3b, optional for boot frame in 3a |
| **light mode** | same layout, `theme` prop | `kLightPalette` exists but iOS values; no device switch | set `kLightPalette` to §1.1 light values; add a persisted theme setting + `set_appearance()` call at boot (plan 3b Settings); check `SIM_LIGHT=1 sim.sh shots` renders all setup+frame shots |

## 4. Fonts

- `fw/build/fonts` now: `Saira-VariableFont.ttf` (483 700 B, sha256 `9d050fc5a01c85f74c4257c207d50b55d1e40c37308c642f974a2c5003231dde`,
  axes wght 100–900, wdth 50–125, 661 glyphs incl. å ä ö → ← − … – — · • ‹ › × ° ’ “ ”; **no** ● ⇧ ⌫ ✓ ★ ☆; unitsPerEm 1000, hhea 1135/−439,
  has `tnum` in GSUB but **digits are proportional by default** (hmtx `0`=676, `1`=365)), `Inter-{Regular,SemiBold,Bold}.ttf`, `inter-4.1.zip`,
  `MaterialSymbolsRounded{,-icons}.ttf` + `.codepoints`, `icons-subset.ttf`, `NotoSansHK-{Regular,Medium}.otf` (5.7 MB each). It is git-ignored (`build/`) and
  **missing from `tools/font_deps.txt`** (fetch needs name/url/sha256: the upstream is Google Fonts `Saira[wdth,wght].ttf`, OFL; add it with the sha above and the pinned URL, or the repo path the owner used).
- Match: **`Saira-VariableFont.ttf` is the mockups' display font.** `lv_font_conv` cannot read variable fonts: make static instances like the icon font already does
  (`make_fonts.sh` end: `python3 -m fontTools.varLib.instancer file.ttf wght=… wdth=100 -o …`) for wght 300, 400, 500, then `lv_font_conv --bpp 4 --size N -r 0x20-0x7E -r 0xA0-0x17F` + `-r 0x2013,0x2014,0xB7,0x2022,0x2192,0x2190,0x2212,0x2026,0x2039,0x203A,0xD7`.
  Fonts needed for 3a (6): label 12·500, button 15·500, body 16·400, item 20·400, title 28·300, readout 44·300 (digits, `:`, `/`, `.`, `−` + units' letters if units use it); hero 96·300 (digits only) is plan 3b. Run `tools/tabular_digits.py` on every font that draws numbers (it equalises widths of 0-9).
  Est. image size: ~6 × 15–35 KB ≈ 120 KB vs 151 KB Inter text now, plus **−366 KB** when the zh fonts go.
- Line-height patch required (see §3 type row): add a post-step beside `fix_font_cmaps.py` that sets `.line_height`/`.base_line` per font to the role box.
- Symbols not in Saira (`⇧ ⌫ ● ✓`): the keyboard shift/delete and tab icons must come from the icon font or drawn lines. Mockup icons are **1.5 px stroke outlines**; current icon font is Material Symbols Rounded **FILL 1, wght 500**. Closest available: re-instance the already-downloaded variable Material Symbols at `FILL=0 wght=300 opsz=20` (`make_fonts.sh` instancer line) for tab/chevron/keys at 20/22 px; glyphs: home `E9B2`, routines `E241` (format_list_bulleted; mockup is 3 bars with a short last: `E8D2` sort / `E896` notes optional), stats `E26B`, music `E405`, settings tune `E429`, shift `E5D8` (arrow_upward) , backspace `E14A`, chevron `E5CC`/`E5E0`.
- **Japanese tags:** DL line 38 says a small fixed set of pre-rendered glyphs; no 3a screen uses one. For 3b: `次 週 前回` (+ `ルーティン` only if the owner keeps the DL sketch) at 12 px/500 from `NotoSansHK-Regular.otf`/`Medium` (already pinned; kana + the three kanji exist; JP forms of 次/週 differ slightly from HK: mockup loads Noto Sans JP, **not pinned**: add `NotoSansJP` to `font_deps.txt` if exact forms matter) → one 12 px font `font_tag` with `--symbols "次週前回…"`, ≈ 3 KB; set it as `font_label.fallback`.
- **Unifont:** DL says "Unifont as fallback (as in the sibling projects)". Not in this repo (`grep`: only DESIGN-LANGUAGE mentions it). esp32-music-display builds a 1 bpp flash table (`tools/make_unifont.py`, ≈1.7 MB, read per glyph via a partition store; `partitions.csv` there). Here the `art` partition (0xa40000, 0xc0000 = 768 KB, empty) is too small for it; without it, non-Latin Wi-Fi names draw LVGL's missing-glyph box (`LV_USE_FONT_PLACEHOLDER 1`). Recommend: defer Unifont (not needed for the empty frame or Wi-Fi flow with Latin names); record as a 3b item.

## 5. Dead commute code (verified by grep; "outside" = components other than ui_kit, `sim/`, `tests/`, `main/`)

| item | users | safe to remove? | touches |
|---|---|---|---|
| zh fonts `font_zh_{body,footnote,headline,title2,ring_text,ring_state}.c` + `font_art_fu_*` | `fallback` of Inter fonts; art 福 fonts linked by `art.cpp` only; zh text is rendered nowhere (all setup/frame use `Language::en`) | yes after dropping the fallbacks (Saira fonts have none) | `make_fonts.sh` (`make_text_font`, ring/state/fu blocks), `fonts.h`, `check_glyphs.py` (checks the zh column: restrict to `en`), `copy_chars.py`, `tests/host/copy/copy_test.cpp` ("every copy id has every language") if columns drop |
| countdown/ring/row fonts `font_countdown*`, `font_row_word`, `font_ring_*` | `Role::big_value…ring_state` used only by `value_block` in roles.cpp (commute) | yes with the roles | `roles.cpp:36-75,141-299`, `roles.h` roles/`BlockForm`/`ValueBlock`, `check_glyphs.py` COUNTDOWN/RING/GO lists, `make_fonts.sh` |
| unused copy rows: `vehicle_subway`, `vehicle_subway_short`, `cancelled_trip`, `leave_go`, `duration_{days,hours,minutes}_part`, `updated_at`, `cancel`, `auto_dim`, `resumes_on`, `skipped_day`, `happy_birthday`, `happy_birthday_named`, `birthday_of`, `names_of_two`, `language_english`, `colour_adjustment`, `vehicle_cancelled_{metro,commuter_train,tram,bus,boat,train}` (24 by id search; of the 74 rows only `cancelled_trip, leave_go, updated_at, cancel, auto_dim, resumes_on, skipped_day, language_english, colour_adjustment, vehicle_cancelled_*` (15) are referenced nowhere in `src`, the other 9 are used only inside `copy/src/model` formatters) | none outside copy tests/tools | yes, rows + their formatters (`format_birthday_line`, lunar/date helpers in `copy/src/model`) | `tests/host/copy/copy_test.cpp` cases at lines ~40-66, 70-78, 107-170; `make_fonts.sh` (`leave_go`, `cancelled_trip`, duration rows); `check_glyphs.py` ROW lists |
| `app/model/page_stack.{h,cpp}` | **only** `tests/host/app/page_stack_test.cpp`; test keys `"commutes"`, `"commute_detail"`, `"display"`, `"auto_dim"` (lines 14-22,38,44,52-59) | yes unused today; DL says Settings is a chain of pages so 3b may want one: either delete and re-add, or keep and rewrite test keys to `settings`/`wifi` | `components/app/README.md:3`, `tests/host/CMakeLists.txt` (glob, no edit) |
| `main` REQUIRES `demo` | `main/CMakeLists.txt` REQUIRES list; `app_main.cpp` includes nothing from demo. `demo` is used by `sim/sim_app.cpp`, `sim/scenarios/sim_scenarios_setup.cpp`, `sim/sim_memory_kv_store.h`, `tools/check_purity.py` (+ test) | remove from `main` REQUIRES only; the component stays for the sim | `main/CMakeLists.txt:6`; `demo_system_time.h:2` comment mentions `CONFIG_COMMUTE_DEMO_DATA` (no such Kconfig: stale) |
| commute tables in `check_layout.py` | **already empty** (`FIXED/AT_LEAST/SQUARE/… = {}`, line 21-32); RESUME's claim is stale | nothing to prune | – |
| commute tables in `check_roles.py` | only `RETIRED` kIconSubway/`\uE56F` (line 40-42); `BANNED` is generic | optional: drop RETIRED; keep `BANNED` | `check_roles.py:40-42,58-62`; any new Saira role/token names must keep passing BANNED (`font_*`, `kType*`, `kSpace*`, raw pixel sizes outside `uk/src/ui`) |
| `icons.h` leftovers | `kIconSettings E429` and `kIconVehicleTypes E429` duplicate (line ~56 and ~60); `kIconTrainFront = kIconCommuterTrain`, `kIconGear E8B8`, `kIconClock EFD6` have **no users outside icons.h**; also unused: Walk, Metro (`is_metro_icon` used in roles.cpp `make_t_mark`), Bus, CommuterTrain, LocalTrain, Tram, Boat, Warning (used by roles.cpp warning panel), CloudOff, EventBusy, DayOff, Pause, Transit, Select/Selected, Calendar, Language, Display, LightMode, DarkMode, Brightness*, Bedtime, AutoDim, NightShift, Colour, Rotation, Birthday, Add, QrCode, Address, Place, Destination, Thermometer, Weather | yes for the whole commute set; used by 3a: Home, Routines, Stats, Music, Settings, Chevron, Close, Wifi, WifiOff, Error, Check, Add (later) | `icons.h`, `tools/icon_chars.py` (reads icons.h), icon fonts shrink; `check_glyphs.py` ICON_FONTS |
| setup view members | `WifiListView::joined`, `failed_network`; params `on_joined`, `on_continue`: **no caller sets them** (`setup_controller.cpp:143-158` builds only networks/is_scanning/is_empty_scan/is_joining; passes 4 args) → safe to delete with `wifi_list.cpp:22-30,41-47,70-72`; `is_empty_scan`, `is_joining` used. `WifiProblem::needs_enterprise_login`: **never constructed** (controller uses only_5ghz, cant_join); `network::Usability::needs_enterprise_login` is separate and used (network list, tests) – keep | yes | `setup_views.h:35-45,75`, `wifi_unusable.cpp` (`is_cant_join` branches), copy `wifi_enterprise_detail` (then unused), `continue_button` |
| ui_kit widgets, no use outside ui_kit/sim gallery/tests | `qr_code.cpp` (`make_qr_code`: none); `art*.cpp` + `art_scene/art_snapshots` model (only their tests `art_scene_test`, `art_snapshots_test`); `weather_icons.h` (none); `line_chip.cpp`, `line_badge.cpp`, `kLine*`, `make_ride_mark/route_chips/t_mark/trip_arrow/ink_line` (none); `glance.cpp` (`make_time_ring/bar`, logo, `make_joining_wifi_line`: none); `alert.cpp` (`make_alert` none); `notice_line.cpp`, `warning_panel_plan`, `make_warning_panel` (none; note `warning_panel_plan.h` has no test); `chip.cpp` (`make_chip` none); `reorder.cpp` + `reorder_plan` (test only); `pickers.cpp` + `time_wheel` (sim gallery `ui_kit.controls` + `time_wheel_test`); `sticky_header.cpp`; `in_place.cpp`; `search_field.cpp` (`make_search_field/place_field`: gallery only); `bilingual_text` | **keep:** `bilingual_text` (`BilingualText`/`to_bilingual` used by all setup views and by `make_*` APIs), `tap_guard` (board, serial_dispatch), `layout_tags` (sim checks), `text_fit`, `tap_travel`, `ink` (only `ink_test`, tied to ring centring: can go with the commute roles), `grouped_list` basics (`add_list_row`, `add_wifi_row_icons`), `segmented`, `text_field`/`password_field`, `keyboard`, `make_spinner`, `tab_bar`, nav_bar. **Remove** the rest, but only after editing the sim gallery | `sim/scenarios/sim_scenarios_ui_kit.cpp` (uses pickers, segmented, text/search field, switches, tab bar), `tests/host/ui_kit/{art_scene,art_snapshots,reorder_plan,time_wheel,ink}_test.cpp`, `uk/CMakeLists.txt` (globs), `sim/sim_text_check.cpp:483` (comment on sticky header) |
| stale comments | `demo_system_time.h:2`; "SL"/commute wording in `logbook` comments, `tokens.h:9-12`, `roles.h` | trivial | `rg -n "SL\b|Resväg|Tidtabell|commute" fw/components` |

## 6. What checks assert (a restyle must keep or update)

- `tools/test-host.sh`: `check_purity.py`; **`check_glyphs.py`** (every copy-table char sv+zh+en in each text font chain incl. `LATIN_EXTRA` `–—·•●→←−…⇧⌫✓★☆”`; countdown/ring/go fonts' digit sets; icon fonts have every `icons.h` icon; reads `uk/src/ui/fonts/*.c`) → update `TEXT_FONTS`, drop COUNTDOWN/RING/GO lists, restrict columns to `en`, replace `LATIN_EXTRA` with Saira's set, add `font_tag`; then host build; **`check_roles.py`** (no `kType*`, `kSpace*`, `font_*`, hand pixels/pads outside `uk/src/ui` + token headers; exempt files `tokens.h type_tokens.h fonts.h roles.h layout_tags.h`: keep new tokens inside them); doctest suite (238 tests); `log_dump`, `summarize_log`, `device_run` tool tests (do not touch styling).
- Host tests that mention styling: **none assert colours/fonts/roles** (`grep kColor|font_|kType|Palette tests/` → nothing). Text asserts that a restyle can hit: `boot_heading_test.cpp` (`SIBYL SYSTEM OS V0.0.0`), `app_tabs_test.cpp` (labels via `get_copy(…, en)` = HOME ROUTINES STATS MUSIC SETTINGS), `copy_test.cpp` (all rows × 3 languages; "the workout tab names and the boot heading are English in every language", ~line 169), `keyboard_keys_test.cpp` (full keyboard pages: shift/123/#+=/ABC, `@` on digits; search mode asserts å ö ä via keyboard_keys.cpp lines 9-15).
- `tools/sim.sh shots`: runs all 18 scenarios (`app, app_states, setup, setup.password, setup.unusable, setup.offline, start_up, start_up.handover, ui_kit.type/colors/lists/controls/keyboard_letters/keyboard_full/keyboard_digits/keyboard_symbols/tab_bar, smoke`), writes PNGs to `build/sim-shots/`, then `check_roles.py`, `check_layout.py` (empty tables: records for `app/setup/start_up` families must be zero or get a `FIXED`/`AT_LEAST` entry; ui_kit family skipped), contact sheets. `SIM_LIGHT=1` → `build/sim-shots-light/`.
- Sim in-process checks (run per scenario after layout): `sim_layout_check.cpp`: §1 every text height is a whole multiple of its role line box (see Saira patch), §2 every padded flex container carries a spacing tag (use `ui_kit::stack/line`, never raw `lv_obj_set_style_pad_*` outside `uk/src/ui`), §3 value roles, **§4 space bar centred, keyboard found as `lv_buttonmatrix` with a key whose text is `" "`**, §5 sizes per layout, §6 centred labels (tabs, segments), §7 ring. `sim_text_check.cpp`: no overlap/clipping, 4 px side-by-side gap (`kSpace4`), aligned left edges. `sim_tab_check.cpp`: 480×480 screen, nothing within 4 px above the tab bar, nothing off the sides, nothing over the keyboard. `app` scenario: `find_label_centre("09:41")` (status clock), taps each tab by its label text and ends on HOME (`check_app_tabs`). `sim_scenarios_ui_kit.cpp` gallery references `kColor{Background,Label,SecondaryLabel,TertiaryLabel,Accent,Red,Green,Orange,Yellow,Separator,Fill,Pressed,SelectedFill,GroupedBackground,Chevron,Key,KeySpecial,Keyboard}`, `kLine{Red,Green,Blue,BusBlue}`, `kSpace4`, `kSmallRadius`, `kMinTouchPx`: removing/renaming these tokens means editing that file (it is under `sim/`, so `check_roles.py` does not ban it).
- Not asserted anywhere: pixel colours, letter spacing, uppercase. So the owner's look is verified only by shots (`sim.sh shots` → compare against the mockups) and on the board (`tools/device.sh`, port `/dev/cu.usbserial-16`).

## Open points for the plan
1. Dim 0.62 and warn `#9A6417` (mockups) over DL's 55 % / `#B7791F`; update `DESIGN-LANGUAGE.md` table accordingly.
2. Uppercase: copy rows vs role-level transform. Letter-spacing rounds to whole px.
3. Keep copy table's sv/zh columns for now (cheap) or drop them with the zh fonts (touches copy_test, check_glyphs, copy_chars).
4. å ä ö in the keyboard (RESUME: owner's call).
5. Icon style: outline Material (wght 300, FILL 0) as the nearest to the 1.5 px stroke mockup icons; true parity needs drawn lines/paths.
6. Pairing mockup has a number-entry keypad and code boxes (28/300, 52 px): out of 3a (plan 4), but the keypad key style = Keyboard word-key outline.
