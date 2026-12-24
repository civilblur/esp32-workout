#!/usr/bin/env python3
"""Points the digits 0-9 of a font at their tabular figures, so lv_font_conv (which ignores GSUB) draws them tabular.

Saira's digits are proportional by default but the font has a `tnum` feature (a single substitution per digit).
This reads that feature from GSUB and rewrites the cmap entries U+0030-U+0039 to the substitute glyphs, so every
digit has one advance width. Kerning is untouched.

Usage: python3 tools/freeze_tnum.py in.ttf out.ttf   (tools/make_fonts.sh runs it on each static Saira instance)
"""
import sys

from fontTools.ttLib import TTFont

DIGITS = range(0x30, 0x3A)


def get_tnum_map(font: TTFont) -> dict[str, str]:
    """The glyph name each glyph is replaced by under `tnum` (single substitutions only)."""
    gsub = font["GSUB"].table
    lookup_indexes: set[int] = set()
    for record in gsub.FeatureList.FeatureRecord:
        if record.FeatureTag == "tnum":
            lookup_indexes.update(record.Feature.LookupListIndex)
    mapping: dict[str, str] = {}
    for index in sorted(lookup_indexes):
        for subtable in gsub.LookupList.Lookup[index].SubTable:
            if subtable.LookupType == 7:  # extension
                subtable = subtable.ExtSubTable
            if subtable.LookupType == 1:
                mapping.update(subtable.mapping)
    return mapping


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    font = TTFont(argv[0])
    tnum = get_tnum_map(font)
    for table in font["cmap"].tables:
        if not table.isUnicode():
            continue
        for code in DIGITS:
            name = table.cmap.get(code)
            if name is None:
                continue
            if name in tnum.values():  # a table that shares its dict with one already rewritten
                continue
            if name not in tnum:
                raise SystemExit(f"freeze_tnum: {argv[0]}: U+{code:04X} ({name}) has no tnum substitute")
            table.cmap[code] = tnum[name]
    widths = {font["hmtx"][font.getBestCmap()[code]][0] for code in DIGITS}
    if len(widths) != 1:
        raise SystemExit(f"freeze_tnum: digits still have {len(widths)} widths: {sorted(widths)}")
    font.save(argv[1])
    print(f"freeze_tnum: {argv[1]}: digits {widths.pop()} units wide")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
