#!/usr/bin/env python3
"""Rewrites the "format 0 full" cmaps of LVGL fonts made by lv_font_conv so a missing glyph stays missing.

lv_font_conv 1.5.3 writes a code point that the font lacks, inside a format 0 full range, as offset 0. LVGL 9.2
reads offset 0 as "the range's first glyph", so the missing character is drawn as a different one (警 drew 諑).
This turns each such range into a sparse tiny range (a sorted list of the code points that exist), which LVGL
looks up by binary search: a missing code point finds nothing, falls back, and shows the placeholder box.
Glyph ids and bitmaps do not change. Running it twice changes nothing.

Usage: python3 tools/fix_font_cmaps.py font.c [font.c ...]     (tools/make_fonts.sh runs it on every font)
"""

import re
import sys
from pathlib import Path

OFFSET_LIST = re.compile(r"static const uint8_t glyph_id_ofs_list_(\d+)\[\] = \{(.*?)\};", re.S)
FULL_CMAP = re.compile(
    r"\.unicode_list = NULL, \.glyph_id_ofs_list = glyph_id_ofs_list_(\d+), "
    r"\.list_length = (\d+), \.type = LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL")


def format_list(values: list[int]) -> str:
    rows = [", ".join(f"0x{value:x}" for value in values[start:start + 8]) for start in range(0, len(values), 8)]
    return "\n    " + ",\n    ".join(rows) + "\n"


def fix_cmaps(text: str) -> str:
    unicode_lists: dict[str, list[int]] = {}

    def replace_list(match: re.Match) -> str:
        index = match.group(1)
        offsets = [int(value, 0) for value in re.findall(r"0x[0-9a-fA-F]+|\d+", match.group(2))]
        # The first code point of a range always exists (offset 0); any later offset 0 is a missing glyph.
        present = [0] + [relative for relative, offset in enumerate(offsets) if relative > 0 and offset != 0]
        if [offsets[relative] for relative in present] != list(range(len(present))):
            raise ValueError(f"glyph_id_ofs_list_{index}: glyph ids are not consecutive")
        unicode_lists[index] = present
        return f"static const uint16_t unicode_list_{index}[] = {{{format_list(present)}}};"

    text = OFFSET_LIST.sub(replace_list, text)

    def replace_cmap(match: re.Match) -> str:
        index = match.group(1)
        return (f".unicode_list = unicode_list_{index}, .glyph_id_ofs_list = NULL, "
                f".list_length = {len(unicode_lists[index])}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY")

    return FULL_CMAP.sub(replace_cmap, text)


def main(paths: list[str]) -> int:
    for path in map(Path, paths):
        text = path.read_text(encoding="utf-8")
        fixed = fix_cmaps(text)
        if fixed != text:
            path.write_text(fixed, encoding="utf-8")
            print(f"fix_font_cmaps: {path.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
