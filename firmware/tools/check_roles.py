#!/usr/bin/env python3
"""The layout system's raw-token check (docs/superpowers/specs/2026-12-03-layout-system.md, section 4, check 1).

Screens name type roles and spacing roles (ui_kit/roles.h), never a font, a type token or a pixel value. In
components/** this fails on direct type-token, font, pixel and hand-placement use, except where the role map and the
widgets live: components/ui_kit/src/ui/** (roles.cpp and the widget internals) and ui_kit's token headers.

Banned outside those (a comment line is skipped):
  kType…, kSpace<n>, kGap, kMargin, kRowHeight, kBilingualRowHeight, set_type(, font_…, the text font, line and letter
  spacing setters, translate_x/y, lv_obj_set_pos/x/y/align, lv_obj_align(_to), lv_obj_center, a padding or margin other
  than a literal 0, and a literal number other than 0 in a size, width or height setter (LV_PCT, LV_SIZE_CONTENT,
  ui_kit::size and measured values are fine).

Retired pictures, banned everywhere in components/** and sim/** (ui_kit too; a comment line is skipped):
  kIconSubway and its glyph \uE56F, the tunnel (owner 2026-12-13: the metro is always the T mark, ui_kit::kIconMetro).

Usage: python3 tools/check_roles.py   (exit 1 and one line per hit; tools/test-host.sh and tools/sim.sh shots run it)
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
EXEMPT_DIRS = [REPO / "components/ui_kit/src/ui"]
EXEMPT_FILES = {REPO / "components/ui_kit/include/ui_kit" / name
                for name in ("tokens.h", "type_tokens.h", "fonts.h", "roles.h", "layout_tags.h")}

BANNED = [
    (re.compile(r"\bkType[A-Z]\w*"), "a type token: name a type role (ui_kit::Role)"),
    (re.compile(r"\bkSpace\d+"), "a spacing token: name a spacing role (ui_kit::Gap, Inset)"),
    (re.compile(r"\bk(Gap|Margin|RowHeight|BilingualRowHeight)\b"), "a spacing token: name a spacing role"),
    (re.compile(r"\bset_type\("), "set_type: make the text with ui_kit::text in a role"),
    (re.compile(r"\bfont_\w+\b"), "a font: name a type role"),
    (re.compile(r"lv_obj_set_style_text_(font|line_space|letter_space)\("), "a font style: name a type role"),
    (re.compile(r"translate_[xy]\("), "a hand offset: lay it out with flex or grid"),
    (re.compile(r"\blv_obj_set_(pos|x|y|align)\("), "a hand placement: lay it out with flex or grid"),
    (re.compile(r"\blv_obj_align(_to)?\("), "a hand placement: lay it out with flex or grid"),
    (re.compile(r"\blv_obj_center\("), "a hand placement: lay it out with flex or grid"),
    (re.compile(r"lv_obj_set_style_(pad|margin)_\w+\(\s*[^,]+,\s*+(?!0\s*,)"),
     "a padding or margin: name a spacing role (ui_kit::set_inset, stack, line, set_gap_before)"),
    (re.compile(r"lv_obj_set_(size|width|height)\([^;]*?\b(?<![\w.])(?!0\b)\d+\b"),
     "a pixel size: use ui_kit::size, LV_PCT, LV_SIZE_CONTENT or a measured value"),
    (re.compile(r"lv_obj_set_style_(min_|max_)?(width|height)\([^;]*?\b(?<![\w.])(?!0\b)\d+\b"),
     "a pixel size: use ui_kit::size, LV_PCT, LV_SIZE_CONTENT or a measured value"),
]
RETIRED = [
    (re.compile(r"\bkIconSubway\b|\\uE56F"), "the tunnel glyph is retired: the metro is the T mark (ui_kit::kIconMetro)"),
]
# A size setter's literal is fine inside LV_PCT(...).
PCT = re.compile(r"LV_PCT\(\s*\d+\s*\)")


def is_exempt(path: Path) -> bool:
    return path in EXEMPT_FILES or any(parent in path.parents for parent in EXEMPT_DIRS)


def check_file(path: Path, banned=BANNED) -> list[str]:
    hits = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        code = line.split("//", 1)[0]
        if not code.strip():
            continue
        code = PCT.sub("LV_PCT(x)", code)
        for pattern, why in banned:
            if pattern.search(code):
                hits.append(f"{path.relative_to(REPO)}:{number}: {why}: {line.strip()}")
    return hits


def main() -> int:
    hits = []
    for path in sorted((REPO / "components").rglob("*")):
        if path.suffix not in (".cpp", ".h") or "/fonts/" in str(path) or is_exempt(path):
            continue
        hits += check_file(path)
    for path in sorted([*(REPO / "components").rglob("*"), *(REPO / "sim").rglob("*")]):
        if path.suffix in (".cpp", ".h") and "/fonts/" not in str(path):
            hits += check_file(path, RETIRED)
    for hit in hits:
        print(hit)
    print(f"check_roles: {'ok' if not hits else str(len(hits)) + ' raw token or pixel uses'}")
    return 1 if hits else 0


if __name__ == "__main__":
    sys.exit(main())
