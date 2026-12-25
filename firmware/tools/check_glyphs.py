#!/usr/bin/env python3
"""Checks that the generated UI fonts draw every character the screen can show.

Reads components/ui_kit/src/ui/fonts/*.c (what LVGL actually gets, after tools/fix_font_cmaps.py): for each text font,
every character of the copy table's en column (the screen shows English only) and of the dates the copy component
makes must be in the font, but for the Japanese tags (U+3000 on), which must be in font_tag; font_numeral has its digits and
"-", tabular; each icon font every icon of components/ui_kit/include/ui_kit/icons.h. Exit 1 and one line per missing
character ("font_body: U+00E9 é missing") otherwise.

Also keeps server/web/src/model/boardGlyphs.ts, the body font's characters as ranges, the same as the font: the web
app's STEPS field names what the board would not draw. It fails while the file is stale; --write-web writes it.

Usage: python3 tools/check_glyphs.py [--write-web]   (run from anywhere; tools/make_fonts.sh runs it last)
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from copy_chars import read_en_text, read_generated_text  # noqa: E402
from icon_chars import read_icons  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
FONT_DIR = REPO / "components/ui_kit/src/ui/fonts"
COPY_TABLE = REPO / "components/copy/include/copy/copy_table.inc"
TEXT_FONTS = ["font_label", "font_button", "font_body", "font_item", "font_title", "font_readout"]
LATIN_EXTRA = "\u2013\u2014\u00b7\u2022\u2192\u2190\u2212\u2026\u2039\u203a\u00d7\u00b0\u2019\u201c\u201d"  # the text fonts promise these too
# The readout draws numbers only: digits, the characters of a time or a quantity, and the letters of its units.
READOUT_CHARS = sorted(set(map(ord, "0123456789:./\u2212% ABCDEFGHIJKLMNOPQRSTUVWXYZ")))
ICON_FONTS = ["font_icon", "font_icon_tab", "font_icon_small"]
RING_FONT, RING_ICON = "font_icon_ring", "play_arrow"  # the large play ring's triangle, alone in its font
# The boot screen's coefficient (Role::numeral): digits and "-" only.
NUMERAL_FONT = "font_numeral"
NUMERAL_CHARS = sorted(set(map(ord, "0123456789-")))
# The Japanese tags (Role::tag): the copy table's characters from U+3000 on, which no text font draws.
TAG_FONT = "font_tag"
TAG_START = 0x3000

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


GLYPH_DSC = re.compile(r"static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc\[\] = \{(.*?)\n\};", re.S)
ADV_W = re.compile(r"\.adv_w = (\d+)")


def read_digit_advances(path: Path) -> dict[str, int]:
    """The advance width (1/16 px) of each of '0'..'9' in a generated font, by glyph id through its cmaps."""
    text = path.read_text(encoding="utf-8")
    unicode_lists = {m.group(1): read_numbers(m.group(2)) for m in UNICODE_LIST.finditer(text)}
    advances = [int(value) for value in ADV_W.findall(GLYPH_DSC.search(text).group(1))]
    block = CMAP_BLOCK.search(text)
    result: dict[str, int] = {}
    for match in CMAP_ENTRY.finditer(block.group(1)):
        start, length, glyph_start, body, kind = (int(match.group(1)), int(match.group(2)), int(match.group(3)),
                                                  match.group(4), match.group(5))
        list_name = re.search(r"\.unicode_list = \w+_(\d+),", body)
        for digit in "0123456789":
            code = ord(digit)
            if kind == "LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY" and start <= code < start + length:
                result[digit] = advances[glyph_start + code - start]
            elif kind.startswith("LV_FONT_FMT_TXT_CMAP_SPARSE") and list_name:
                members = unicode_lists[list_name.group(1)]
                if code - start in members:
                    result[digit] = advances[glyph_start + members.index(code - start)]
    return result


def check_digit_widths(font: str) -> list[str]:
    """Every digit of a text font has one advance width (tabular figures: a number's digits line up in a column)."""
    advances = read_digit_advances(FONT_DIR / f"{font}.c")
    if set(advances) != set("0123456789"):
        return [f"{font}: digits {sorted(set('0123456789') - set(advances))} missing"]
    if len(set(advances.values())) != 1:
        return [f"{font}: digits are not tabular: " + " ".join(f"{d}={advances[d]}" for d in sorted(advances))]
    return []


TYPE_HEADER = REPO / "components/ui_kit/include/ui_kit/type_tokens.h"
TYPE_STYLE = re.compile(r"TypeStyle kType\w+\{&(font_\w+), (\d+),")
LINE_HEIGHT = re.compile(r"\.line_height = (\d+),")


def check_line_boxes() -> list[str]:
    """Every font is as tall as its type token's line (so a label or an icon fills its line box and centres in it)."""
    wrong = []
    for font, box in TYPE_STYLE.findall(TYPE_HEADER.read_text(encoding="utf-8")):
        height = LINE_HEIGHT.search((FONT_DIR / f"{font}.c").read_text(encoding="utf-8")).group(1)
        if height != box:
            wrong.append(f"{font}: line_height {height}, its type token says {box}")
    return wrong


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


WEB_GLYPHS = REPO.parent / "server/web/src/model/boardGlyphs.ts"
WEB_GLYPHS_FONT = "font_body"  # the steps' and the note's role on the board (Role::body)


def make_web_glyphs(chars: set[int]) -> str:
    ranges: list[list[int]] = []
    for code in sorted(chars):
        if ranges and code == ranges[-1][1] + 1:
            ranges[-1][1] = code
        else:
            ranges.append([code, code])
    lines = "\n".join(f"  [0x{a:04x}, 0x{b:04x}]," for a, b in ranges)
    return ("/**\n * The characters the board's body font draws (the steps' and the note's), as ranges. Generated by\n"
            " * firmware/tools/check_glyphs.py --write-web from the generated font: do not edit.\n */\n"
            "export const BOARD_TEXT_RANGES: readonly (readonly [number, number])[] = [\n" + lines + "\n];\n")


def check_web_glyphs(chars: set[int], write: bool) -> list[str]:
    wanted = make_web_glyphs(chars)
    if write:
        WEB_GLYPHS.write_text(wanted, encoding="utf-8")
        return []
    if not WEB_GLYPHS.exists() or WEB_GLYPHS.read_text(encoding="utf-8") != wanted:
        return [f"{WEB_GLYPHS.relative_to(REPO.parent)} is stale: run tools/check_glyphs.py --write-web"]
    return []


def main() -> int:
    en_text = read_en_text(str(COPY_TABLE))
    tag_wanted = sorted({ord(ch) for ch in en_text if ord(ch) >= TAG_START})
    wanted = sorted({ord(ch) for ch in en_text + read_generated_text() + LATIN_EXTRA + "".join(map(chr, range(0x20, 0x7F)))
                     if ord(ch) < TAG_START})
    cache: dict[str, tuple[set[int], str | None]] = {}
    missing_count = 0
    for font in TEXT_FONTS:
        have = get_chain_chars(font, cache)
        for code in READOUT_CHARS if font == "font_readout" else wanted:
            if code not in have:
                print(f"{font}: U+{code:04X} {chr(code)} missing")
                missing_count += 1
    for font, codes in ((TAG_FONT, tag_wanted), (NUMERAL_FONT, NUMERAL_CHARS)):
        have = get_chain_chars(font, cache)
        for code in codes:
            if code not in have:
                print(f"{font}: U+{code:04X} {chr(code)} missing")
                missing_count += 1
    for font in TEXT_FONTS + [NUMERAL_FONT]:
        for line in check_digit_widths(font):
            print(line)
            missing_count += 1
    for line in check_line_boxes():
        print(line)
        missing_count += 1
    for font in ICON_FONTS:
        have = get_chain_chars(font, cache)
        for code, name in read_icons():
            if code not in have:
                print(f"{font}: U+{code:04X} {name} missing")
                missing_count += 1
    for code, name in read_icons():
        if name == RING_ICON and code not in get_chain_chars(RING_FONT, cache):
            print(f"{RING_FONT}: U+{code:04X} {name} missing")
            missing_count += 1
    for line in check_web_glyphs(get_chain_chars(WEB_GLYPHS_FONT, cache), "--write-web" in sys.argv[1:]):
        print(line)
        missing_count += 1
    if missing_count:
        print(f"check_glyphs: {missing_count} failures", file=sys.stderr)
        return 1
    print(f"check_glyphs: ok ({len(wanted)} characters, {len(TEXT_FONTS)} text fonts, {len(tag_wanted)} tag characters, "
          f"the numeral, {len(ICON_FONTS)} icon fonts with {len(read_icons())} icons)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
