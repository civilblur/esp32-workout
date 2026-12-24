# Revision of plan 3a firmware look (2026-12-24)

Plan: `2026-12-24-firmware-look.md`, revised from the code review (`…-review.md`, numbers R1–R34) and the UX review
(U1–U19). 6 tasks → 10: old Task 3 split into 3 (fonts) and 4 (roles, upper-casing); old Task 4 into 5 (widgets) and
6 (keyboard); old Task 5 is 7 (now with the header); old Task 6 into 8 (setup flow), 9 (setup pages) and 10 (board,
docs). Review Focus gained 6 (saved network at boot still goes HOME); every Focus line names the test that pins it.

## Code review

- R1 blocker, glance holds spinner and Wi-Fi glyphs: Task 1 (move to `spinner.cpp`, `wifi_icons.cpp`; icons keep list).
- R2 blocker, upper-casing breaks sim lookups: Task 4 (`find_label.cpp` matches the upper-cased text).
- R3 blocker, space key: Task 6 (`kKeySpace` stays `" "`, `key_space` copy row drawn, widths, new §4 rule).
- R4 blocker, `tabular_digits.py` needs no kerning: Task 3 (`freeze_tnum.py`, kerning kept; `tabular_digits.py`
  deleted in Task 1 with the countdown fonts it served).
- R5 upper-casing call sites: Task 4 (`shown_text` and the listed call sites).
- R6 tokens test can't compile: Task 2 (`palette.h`, `EXEMPT_FILES`).
- R7 role remap collisions: Task 3 (font map by old names) and Task 4 (rename order, final enum).
- R8 `base_line` from the bottom: Task 3 (formula and the six values).
- R9 `font_icon_large` callers: Task 3 (icon dropped), Task 9 (safe start in the can't-join layout).
- R10 5 GHz title: Task 9 (`wifi_not_listed`; body paragraphs in the text colour per U13, not dim).
- R11 demo radio networks: Task 9 (`AppStart::extra_networks`, `add_network`).
- R12 12 px gap: Task 2 (`Gap::under_header`).
- R13 status bar children: Task 7 (always two children; `update_frame`, `get_frame_key`).
- R14 status bar on setup pages: Task 9, with U14 (status bar, no clock, no status word).
- R15 row inset: Task 5 (no side inset, lines 20–460).
- R16 JOIN button: Task 9 (removed).
- R17 ⇧ ⌫ glyphs: Task 3 (icons, ranges), Task 6 (`draw_key` swaps the font).
- R18 title upper-case: Task 4 (title upper-cases); Task 9 uses U4 instead of the review's new `wifi_cant_join_title`.
- R19 Focus 5 on screen: Task 4 (§8, `copy_test`, SHOW→HIDE).
- R20 keys lookup: Task 4 (`find_label` covers `get_keyboard_key_centre`).
- R21 minor, light shadow: folded, Task 2.
- R22 minor, warn tone: folded, Task 2.
- R23 minor, tab mark: folded, Task 7.
- R24 minor, inclusive x2: folded, Global Constraints, Tasks 7 and 9.
- R25 minor, non-Latin joins: folded, Task 9 `setup.non_latin`.
- R26 minor, light colours checked: folded, Task 9 (`read_sim_pixel`, `setup` and `app`).
- R27 minor, keyboard size checked: folded, Task 6 (§5).
- R28 minor, title cedilla clipping: folded, Task 3 (accepted, ruling).
- R29 minor, keyboard line refs and search mode: folded, Task 1 (search mode deleted), Task 6 (`:8-32`).
- R30 minor, routines icon: folded, Task 3 / Task 7 (`notes` `E26C`), with U19.
- R31 minor, Saira URL: folded, Task 3.
- R32 minor, font bytes command: folded, Task 1 (exact command, run against `main`: 811 979 B).
- R33 minor, password field: folded, Task 5 (no placeholder, SHOW/HIDE inside), Task 9.
- R34 minor, scroll cue: folded, Task 5, with U12.

## UX review

- U1 refused password → password page, JOIN disabled until a WPA length: Task 8 (pure flow first, `is_wpa_password`,
  controller), Task 9 (`setup.password.wrong`, `setup.password`); the saved-network-at-boot rule kept (Focus 6).
- U2 "Don't see your network?" row last, own group: Task 9.
- U3 5 GHz title `wifi_not_listed`: Task 9.
- U4 can't-join title `wifi_cant_join_unnamed`, name in the header: Task 9.
- U5 TRY AGAIN, back to the list, detail reworded: Task 8 (event, controller, copy rows), Task 9 (layout, retry
  scenario).
- U6 5 GHz page only ‹ BACK: Task 8 (`on_try_again` empty), Task 9.
- U7 header rule: Task 2 (DESIGN-LANGUAGE), Task 7 (`make_nav_bar`).
- U8 keyboard always shown on the password page: Task 6 (`pin_keyboard`), Task 9.
- U9 joining row: Task 5 (`set_row_trailing_text`, `set_row_enabled`), Task 8 (`joining_row`), Task 9
  (`setup.joining`).
- U10 field outlined in warn: Task 5 (`set_field_error`), Task 9.
- U11 list lines 20–460: Task 5, Task 9.
- U12 scroll thumb: Task 5, Task 9 (`setup.long_name`).
- U13 can't-join / 5 GHz layout: Task 9.
- U14 status bar right side empty on setup pages: Task 9.
- U15 spinner at the label line's right end: Task 5 (16 px), Task 9.
- U16 JOIN key disabled while joining: Task 6 (`set_keyboard_enabled`, disabled style), Task 9
  (`setup.password.joining`).
- U17 DESIGN-LANGUAGE CONNECT → JOIN: Task 2.
- U18 boot heading fits one line: Task 7 (`start_up` check).
- U19 tab icons named: Global Constraints, Task 3, Task 7.

Minors skipped: none.

## Rulings (each is in the plan under its task, with its cost if wrong)

1. Task 3: tabular digits by freezing Saira's `tnum`; kerning kept.
2. Task 3: `Ģ Ķ Ļ Ņ Ŗ` may clip 1–2 px in `title`.
3. Task 4: `title` upper-cases; network names never go in `title`.
4. Task 5: the scroll thumb shows whenever the column scrolls (`AUTO`).
5. Task 5: Wi-Fi glyph colours (lit `label`, unlit `off`, lock `secondary_label`).
6. Task 6: the space key's label is a drawn copy row; its map text stays `" "`.
7. Task 8: only a password join returns to the password page on `wrong_password`.
8. Task 8: the error line stays until the next JOIN.
9. Task 8: TRY AGAIN shows its joining state where the first join did.
10. Task 8: WPA length counted in bytes.
11. Task 9: setup pages have a status bar with no clock and no status word.
12. Task 9: no JOIN button under the password field.
13. Task 9: the can't-join page's only button is TRY AGAIN; back is the header chevron.
14. Task 9: no row responds while an open network joins, the not-listed row included.
15. Task 9: no spinner on the password page's joining line.
16. Task 9: safe start takes the can't-join layout.
17. Task 9: typing scenarios drive the sim finger inside the scenario.

Also decided without a "Ruling:" line (no finding asked): pressed = `accent_fill` (Global Constraints, from the map);
`KeyboardMode` keeps `full` only; the copy text `"Check that the router is on and in range, then try again."`.
