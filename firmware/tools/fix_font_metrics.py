#!/usr/bin/env python3
"""Sets the line box of a generated LVGL font: `.line_height = box` and the `.base_line` that centres Saira's text in it.

Saira's own line (hhea ascent 1.135 em, descent 0.439 em, 1.574 em in all) is taller than most line boxes of the type
scale (docs: label 16, button 20, body 22, item 26, title 32, readout 44). lv_font_conv writes the font's own height.
This rewrites it to the role's box, putting the half of the difference that the box lacks above and below:

    base_line = box - round((box - 1.574 * size) / 2 + 1.135 * size)       (measured from the bottom of the box)

An icon font's box is its size: its glyphs are drawn on a square em on the baseline, so its line is that em.

It then prints every glyph whose bitmap leaves the box (a glyph is placed at line_height - base_line - ofs_y - box_h
from the top). Those are errors, except the accented letters (U+00C0-U+017D) of font_title, which overflow by
at most 3 px above and 2 px below: `Ģ Ķ Ļ Ņ Ŗ` and the lower-case `ķ ļ ņ ŗ` below (the owner's ruling covers 1-2 px below), and about 30
capitals with a mark above (À É Ô Ñ Ĕ Ě Ğ Š Ž …, 1 px; Ů 2 px; ĺ 3 px: measured here, the plan had not found them).
The mark overflows the top of the box (a title has room above it); moving the baseline would clip the descenders of g, p,
y instead. No title in the copy table has one. Anything else exits 1. Running
it twice changes nothing.

Usage: python3 tools/fix_font_metrics.py font.c box      (run after fix_font_cmaps.py; the size is read from the file)
"""
import re
import sys
from pathlib import Path

SAIRA_LINE = (1.135, 1.574)  # ascent, ascent + descent, in em
ICON_LINE = (1.0, 1.0)       # Material Symbols: a square em standing on the baseline
ACCEPTED = {"font_title": range(0xC0, 0x17E)}  # the accented letters measured to leave the box, U+00C0 À to U+017D Ž
MAX_ACCEPTED_ABOVE = 3                        # ĺ, the measured most
MAX_ACCEPTED_BELOW = 2                        # Ģ Ķ ķ Ļ ļ Ņ ņ Ŗ ŗ

SIZE = re.compile(r"\*\s*Size:\s*(\d+)\s*px")
LINE_HEIGHT = re.compile(r"\.line_height = \d+,")
BASE_LINE = re.compile(r"\.base_line = -?\d+,")
GLYPH_DSC = re.compile(r"static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc\[\] = \{(.*?)\n\};", re.S)
GLYPH = re.compile(r"\.box_w = (\d+), \.box_h = (\d+), \.ofs_x = (-?\d+), \.ofs_y = (-?\d+)")
CMAP_BLOCK = re.compile(r"static const lv_font_fmt_txt_cmap_t cmaps\[\] =\s*\{(.*?)\n\};", re.S)
CMAP_ENTRY = re.compile(r"\.range_start = (\d+), \.range_length = (\d+), \.glyph_id_start = (\d+),(.*?)\.type = (\w+)", re.S)
UNICODE_LIST = re.compile(r"static const uint16_t unicode_list_(\d+)\[\] = \{(.*?)\};", re.S)
NUMBERS = re.compile(r"0x[0-9a-fA-F]+|\d+")


def get_base_line(box: int, size: int, ascent: float, height: float) -> int:
    return box - round((box - height * size) / 2 + ascent * size)


def read_codes(text: str) -> dict[int, int]:
    """glyph id -> code point, through the cmaps (tiny ranges and sparse lists)."""
    lists = {m.group(1): [int(v, 0) for v in NUMBERS.findall(m.group(2))] for m in UNICODE_LIST.finditer(text)}
    codes: dict[int, int] = {}
    for m in CMAP_ENTRY.finditer(CMAP_BLOCK.search(text).group(1)):
        start, length, first, body, kind = int(m.group(1)), int(m.group(2)), int(m.group(3)), m.group(4), m.group(5)
        if kind == "LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY":
            for i in range(length):
                codes[first + i] = start + i
        elif kind.startswith("LV_FONT_FMT_TXT_CMAP_SPARSE"):
            index = re.search(r"\.unicode_list = \w+_(\d+),", body).group(1)
            for i, offset in enumerate(lists[index]):
                codes[first + i] = start + offset
        else:
            raise SystemExit(f"fix_font_metrics: cmap type {kind}: run fix_font_cmaps.py first")
    return codes


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    path, box = Path(argv[0]), int(argv[1])
    text = path.read_text(encoding="utf-8")
    size = int(SIZE.search(text).group(1))
    base_line = get_base_line(box, size, *(ICON_LINE if path.stem.startswith("font_icon") else SAIRA_LINE))
    text = LINE_HEIGHT.sub(f".line_height = {box},", text, count=1)
    text = BASE_LINE.sub(f".base_line = {base_line},", text, count=1)
    path.write_text(text, encoding="utf-8")

    codes = read_codes(text)
    accepted = ACCEPTED.get(path.stem, range(0))
    failures = 0
    for glyph_id, line in enumerate(GLYPH.finditer(GLYPH_DSC.search(text).group(1))):
        box_w, box_h, _, ofs_y = (int(v) for v in line.groups())
        if box_h == 0:
            continue
        top = box - base_line - ofs_y - box_h
        above, below = max(0, -top), max(0, top + box_h - box)
        if above == 0 and below == 0:
            continue
        char = chr(codes.get(glyph_id, 0xFFFD))
        is_accepted = ord(char) in accepted and above <= MAX_ACCEPTED_ABOVE and below <= MAX_ACCEPTED_BELOW
        print(f"fix_font_metrics: {path.stem} U+{ord(char):04X} {char} leaves the box: {above} px above, {below} px below"
              + (" (accepted)" if is_accepted else ""))
        failures += 0 if is_accepted else 1
    print(f"fix_font_metrics: {path.stem} size {size} box {box} base_line {base_line}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
