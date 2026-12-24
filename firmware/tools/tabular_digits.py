#!/usr/bin/env python3
"""Gives the digits of a countdown font one width (tabular figures) and centres each digit in it.

lv_font_conv 1.5.3 can't apply OpenType features (Inter's tnum), so a proportional "1" makes a ticking countdown
jump sideways. This sets the advance width of the glyphs 0-9 to the widest digit's and moves each bitmap by half
the difference. The font must be made with --no-kerning (kerning would undo the equal widths). Running it twice
changes nothing.

Usage: python3 tools/tabular_digits.py font.c [font.c ...]     (tools/make_fonts.sh runs it on the countdown fonts)
"""

import re
import sys
from pathlib import Path

GLYPH = re.compile(r"\{\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+), "
                   r"\.ofs_x = (-?\d+), \.ofs_y = (-?\d+)\}")
DIGIT_RANGE = re.compile(r"\.range_start = 48, \.range_length = (\d+), \.glyph_id_start = (\d+)")


SPARSE = re.compile(r"static const uint16_t unicode_list_(\d+)\[\] = \{(.*?)\};", re.S)
SPARSE_RANGE = re.compile(r"\.range_start = (\d+), \.range_length = \d+, \.glyph_id_start = (\d+),\s*"
                          r"\.unicode_list = unicode_list_(\d+)")


def find_first_digit_id(text: str) -> int:
    """The glyph id of '0': from a 0-9 range, or from a sparse list holding 0-9 in a row."""
    match = DIGIT_RANGE.search(text)
    if match is not None and int(match.group(1)) >= 10:
        return int(match.group(2))
    lists = {number: [int(value, 0) for value in re.findall(r"0x[0-9a-fA-F]+|\d+", body)]
             for number, body in SPARSE.findall(text)}
    for start, first_id, number in SPARSE_RANGE.findall(text):
        codes = [int(start) + offset for offset in lists[number]]
        if all(code in codes for code in range(0x30, 0x3A)):
            index = codes.index(0x30)
            if codes[index:index + 10] == list(range(0x30, 0x3A)):
                return int(first_id) + index
    raise SystemExit("tabular_digits: no run of 0-9 glyphs found")


def make_tabular(text: str) -> str:
    first_id = find_first_digit_id(text)
    if "kern_dsc = NULL" not in text:
        raise SystemExit("tabular_digits: the font has kerning; make it with --no-kerning")
    glyphs = list(GLYPH.finditer(text))
    # glyphs[0] is the reserved id 0.
    digits = glyphs[first_id:first_id + 10]
    widest = max(int(glyph.group(2)) for glyph in digits)
    out = []
    last = 0
    for glyph in digits:
        bitmap, adv_w, box_w, box_h, ofs_x, ofs_y = (int(value) for value in glyph.groups())
        shift = round((widest - adv_w) / 16 / 2)  # adv_w is in 1/16 px
        out.append(text[last:glyph.start()])
        out.append(f"{{.bitmap_index = {bitmap}, .adv_w = {widest}, .box_w = {box_w}, .box_h = {box_h}, "
                   f".ofs_x = {ofs_x + shift}, .ofs_y = {ofs_y}}}")
        last = glyph.end()
    out.append(text[last:])
    return "".join(out)


def main() -> None:
    for name in sys.argv[1:]:
        path = Path(name)
        path.write_text(make_tabular(path.read_text()))


if __name__ == "__main__":
    main()
