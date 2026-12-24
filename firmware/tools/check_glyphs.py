#!/usr/bin/env python3
"""Checks that the generated UI fonts draw every character the screen can show.

Reads components/ui_kit/src/ui/fonts/*.c (what LVGL actually gets, after tools/fix_font_cmaps.py): for each text font,
every character of the copy table's en column (the screen shows English only) and of the dates the copy component
makes must be in the font; each icon font every icon of components/ui_kit/include/ui_kit/icons.h. Exit 1 and one line
per missing character ("font_body: U+00E9 é missing") otherwise.

Usage: python3 tools/check_glyphs.py        (run from anywhere; tools/make_fonts.sh runs it last)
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
TEXT_FONTS = ["font_footnote", "font_body", "font_headline", "font_title2"]
LATIN_EXTRA = "\u2013\u2014\u00b7\u2022\u25cf\u2192\u2190\u2212\u2026\u21e7\u232b\u2713\u2605\u2606\u201d"  # the text fonts promise these too
ICON_FONTS = ["font_icon", "font_icon_tab", "font_icon_large"]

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
    wanted = sorted({ord(ch) for ch in read_en_text(str(COPY_TABLE)) + read_generated_text() + LATIN_EXTRA
                     + "".join(map(chr, range(0x20, 0x7F)))})
    cache: dict[str, tuple[set[int], str | None]] = {}
    missing_count = 0
    for font in TEXT_FONTS:
        have = get_chain_chars(font, cache)
        for code in wanted:
            if code not in have:
                print(f"{font}: U+{code:04X} {chr(code)} missing")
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
    print(f"check_glyphs: ok ({len(wanted)} characters, {len(TEXT_FONTS)} text fonts, {len(ICON_FONTS)} icon fonts with "
          f"{len(read_icons())} icons)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
