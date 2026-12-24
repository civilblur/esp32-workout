#!/usr/bin/env python3
"""Prints every non-ASCII character the copy table needs a font for (sorted, unique, one line).

The zh_hk column's non-ASCII characters, plus any non-ASCII character of the sv and en columns outside the Latin
ranges the fonts cover (0xA0-0x17F and the punctuation list in LATIN_EXTRA); there should be none, so none is lost silently.
Also the characters of the text the copy component makes itself (dates, lunar dates: the string literals in
components/copy/src/model/*.cpp), so "12月2日 星期三" and "十月廿四" never draw as boxes.

Usage: python3 tools/copy_chars.py components/copy/include/copy/copy_table.inc
       python3 tools/copy_chars.py --row <id> latin|cjk components/copy/include/copy/copy_table.inc
         the characters of one row (every column): latin those below U+3000, cjk the rest
"""
import re
import sys
from pathlib import Path

LATIN_EXTRA = set("–—·•●→←−…")
MODEL_DIR = Path(__file__).resolve().parent.parent / "components/copy/src/model"
STRING_LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
TEXT = r'"((?:[^"\\]|\\.)*)"'
# COPY(id, "sv", "zh_hk", "en")
ROW = re.compile(r'^\s*COPY\(\s*\w+\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*\)', re.M)


def read_columns(path: str) -> tuple[str, str]:
    """The Latin columns' text (sv and en) and the zh_hk column's."""
    rows = ROW.findall(open(path, encoding="utf-8").read())
    if not rows:
        raise SystemExit(f"copy_chars: no COPY rows in {path}")
    return "".join(sv + en for sv, _, en in rows), "".join(zh for _, zh, _ in rows)


NAMED_ROW = re.compile(r'^\s*COPY\(\s*(\w+)\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*\)', re.M)


def get_row_chars(path: str, row_id: str, script: str) -> str:
    """The characters of one copy row, every column: latin (below U+3000, the space too) or cjk (the rest)."""
    for name, sv, zh, en in NAMED_ROW.findall(open(path, encoding="utf-8").read()):
        if name == row_id:
            chars = sorted(set(sv + zh + en))
            return "".join(ch for ch in chars if (ord(ch) < 0x3000) == (script == "latin"))
    raise SystemExit(f"copy_chars: no row {row_id} in {path}")


def read_generated_text() -> str:
    """Every string literal of the copy component's model sources: the words it puts together itself."""
    return "".join("".join(STRING_LITERAL.findall(path.read_text(encoding="utf-8")))
                   for path in sorted(MODEL_DIR.glob("*.cpp")))


def get_needed_chars(path: str) -> list[str]:
    sv_text, zh_text = read_columns(path)
    needed = {ch for ch in zh_text if ord(ch) > 0x7E}
    latin_text = sv_text + read_generated_text()  # generated text mixes Swedish and Chinese
    needed |= {ch for ch in latin_text if ord(ch) > 0x7E and not (0xA0 <= ord(ch) <= 0x17F or ch in LATIN_EXTRA)}
    return sorted(needed)


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--row" and sys.argv[3] in ("latin", "cjk"):
        print(get_row_chars(sys.argv[4], sys.argv[2], sys.argv[3]))
    elif len(sys.argv) == 2:
        print("".join(get_needed_chars(sys.argv[1])))
    else:
        raise SystemExit(__doc__)
