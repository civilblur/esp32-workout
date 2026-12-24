#!/usr/bin/env python3
"""Checks that the generated UI fonts draw every character the copy table uses.

Reads components/ui_kit/src/ui/fonts/*.c (what LVGL actually gets, after tools/fix_font_cmaps.py): for each text font,
every character of every copy table column (and of the dates the copy component makes) must be in the font or in its `.fallback` chain; the countdown fonts must
have digits, U+2212 and ':' (font_countdown_row also a long countdown's "h" and "d"); each icon font every icon of
components/ui_kit/include/ui_kit/icons.h. Exit 1 and one line per missing character ("font_body: U+8B66 警 missing") otherwise.

Usage: python3 tools/check_glyphs.py        (run from anywhere; tools/make_fonts.sh runs it last)
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from copy_chars import get_row_chars, read_columns, read_generated_text  # noqa: E402
from icon_chars import read_icons  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
FONT_DIR = REPO / "components/ui_kit/src/ui/fonts"
COPY_TABLE = REPO / "components/copy/include/copy/copy_table.inc"
TEXT_FONTS = ["font_footnote", "font_body", "font_headline", "font_title2"]
COUNTDOWN_FONTS = ["font_countdown", "font_countdown_large", "font_countdown_row"]
# The ring's letter font: the characters of these copy rows (both columns, "{0}" aside) and the digits.
RING_FONTS = ["font_ring_text"]
RING_ROWS = ["leave_now", "duration_days_part", "duration_hours_part", "duration_minutes_part"]
# The ring's state word ("Inställd resa", owner 2026-12-13): the characters of its copy row only.
RING_STATE_FONTS = ["font_ring_state"]
RING_STATE_ROWS = ["cancelled_trip"]
# Leave now's one word in the number's place on a Resväg card and a Tidtabell row ("Gå", owner 2026-12-13).
GO_FONTS = ["font_row_word", "font_ring_word"]
GO_ROWS = ["leave_go"]
LATIN_EXTRA = "\u2013\u2014\u00b7\u2022\u25cf\u2192\u2190\u2212\u2026\u21e7\u232b\u2713\u2605\u2606\u201d"  # the text fonts promise these too
COUNTDOWN_CHARS = "0123456789−:"
# A long countdown's larger part on a card and a Tidtabell row ("4h", "1d", A12): the Latin letters of these rows' sv
# column in the row number's font (zh's larger part keeps the heading role).
ROW_PART_FONTS = ["font_countdown_row"]
ROW_PART_ROWS = ["duration_days_part", "duration_hours_part"]
ICON_FONTS = ["font_icon", "font_icon_tab", "font_icon_large"]

from copy_chars import NAMED_ROW  # noqa: E402  COPY(id, "sv", "zh_hk", "en")
CMAP_BLOCK = re.compile(r"static const lv_font_fmt_txt_cmap_t cmaps\[\] =\s*\{(.*?)\n\};", re.S)
CMAP_ENTRY = re.compile(r"\{\s*\.range_start = (\d+), \.range_length = (\d+), \.glyph_id_start = (\d+),(.*?)\.type = (\w+)\s*\}", re.S)
UNICODE_LIST = re.compile(r"static const uint16_t unicode_list_(\d+)\[\] = \{(.*?)\};", re.S)
OFFSET_LIST = re.compile(r"static const uint8_t glyph_id_ofs_list_(\d+)\[\] = \{(.*?)\};", re.S)
NUMBERS = re.compile(r"0x[0-9a-fA-F]+|\d+")


def read_numbers(text: str) -> list[int]:
    return [int(value, 0) for value in NUMBERS.findall(text)]


def read_font_chars(path: Path) -> tuple[set[int], str | None]:
    """The code points a generated font file draws itself, and the name of its fallback font (or None)."""
    text = path.read_text(encoding="utf-8")
    unicode_lists = {m.group(1): read_numbers(m.group(2)) for m in UNICODE_LIST.finditer(text)}
    offset_lists = {m.group(1): read_numbers(m.group(2)) for m in OFFSET_LIST.finditer(text)}
    block = CMAP_BLOCK.search(text)
    if block is None:
        raise SystemExit(f"check_glyphs: no cmaps in {path}")
    chars: set[int] = set()
    for match in CMAP_ENTRY.finditer(block.group(1)):
        start, length, body, kind = int(match.group(1)), int(match.group(2)), match.group(4), match.group(5)
        list_name = re.search(r"\.(?:unicode_list|glyph_id_ofs_list) = \w+_(\d+),", body)
        index = list_name.group(1) if list_name else None
        if kind == "LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY":
            chars.update(range(start, start + length))
        elif kind == "LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL":  # offset 0 after the first = missing (the LVGL pitfall)
            chars.update(start + i for i, off in enumerate(offset_lists[index]) if i == 0 or off != 0)
        elif kind == "LV_FONT_FMT_TXT_CMAP_SPARSE_TINY":
            chars.update(start + off for off in unicode_lists[index])
        elif kind == "LV_FONT_FMT_TXT_CMAP_SPARSE_FULL":
            chars.update(start + off for off in unicode_lists[index])
        else:
            raise SystemExit(f"check_glyphs: unknown cmap type {kind} in {path}")
    fallback = re.search(r"\.fallback = &(\w+)", text)
    return chars, fallback.group(1) if fallback else None


def get_chain_chars(name: str, cache: dict[str, tuple[set[int], str | None]]) -> set[int]:
    chars: set[int] = set()
    while name:
        path = FONT_DIR / f"{name}.c"
        if not path.exists():
            raise SystemExit(f"check_glyphs: {path} does not exist (run tools/make_fonts.sh)")
        if name not in cache:
            cache[name] = read_font_chars(path)
        font_chars, name = cache[name]
        chars |= font_chars
    return chars


def main() -> int:
    sv_text, zh_text = read_columns(str(COPY_TABLE))
    wanted = sorted({ord(ch) for ch in sv_text + zh_text + read_generated_text() + LATIN_EXTRA + "".join(map(chr, range(0x20, 0x7F)))})
    cache: dict[str, tuple[set[int], str | None]] = {}
    missing_count = 0
    for font in TEXT_FONTS:
        have = get_chain_chars(font, cache)
        for code in wanted:
            if code not in have:
                print(f"{font}: U+{code:04X} {chr(code)} missing")
                missing_count += 1
    for font in COUNTDOWN_FONTS:
        have = get_chain_chars(font, cache)
        for ch in COUNTDOWN_CHARS:
            if ord(ch) not in have:
                print(f"{font}: U+{ord(ch):04X} {ch} missing")
                missing_count += 1
    part_wanted = set()
    for name, sv, _, en in NAMED_ROW.findall(COPY_TABLE.read_text(encoding="utf-8")):
        if name in ROW_PART_ROWS:
            part_wanted |= {ch for ch in (sv + en).replace("{0}", "") if ch.isalpha()}
    for font in ROW_PART_FONTS:
        have = get_chain_chars(font, cache)
        for ch in sorted(part_wanted):
            if ord(ch) not in have:
                print(f"{font}: U+{ord(ch):04X} {ch} missing")
                missing_count += 1
    for fonts, rows, digits in ((RING_FONTS, RING_ROWS, "0123456789"), (RING_STATE_FONTS, RING_STATE_ROWS, ""),
                                (GO_FONTS, GO_ROWS, "")):
        ring_wanted = set(digits)
        for name, sv, zh, en in NAMED_ROW.findall(COPY_TABLE.read_text(encoding="utf-8")):
            if name in rows:
                ring_wanted |= set((sv + zh + en).replace("{0}", ""))
        for font in fonts:
            have = get_chain_chars(font, cache)
            for ch in sorted(ring_wanted):
                if ord(ch) not in have:
                    print(f"{font}: U+{ord(ch):04X} {ch} missing")
                    missing_count += 1
    for font in ICON_FONTS:
        have = get_chain_chars(font, cache)
        for code, name in read_icons():
            if code not in have:
                print(f"{font}: U+{code:04X} {name} missing")
                missing_count += 1
    if missing_count:
        print(f"check_glyphs: {missing_count} missing", file=sys.stderr)
        return 1
    print(f"check_glyphs: ok ({len(wanted)} characters, {len(TEXT_FONTS)} text fonts, {len(COUNTDOWN_FONTS)} countdown fonts, {len(RING_FONTS) + len(RING_STATE_FONTS)} ring fonts, {len(ICON_FONTS)} icon fonts with {len(read_icons())} icons)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
