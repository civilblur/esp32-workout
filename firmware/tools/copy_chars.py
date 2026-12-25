#!/usr/bin/env python3
"""Reads the text the copy table and the copy component's own code put on a screen (tools/check_glyphs.py).

The screen shows English only (the en column); the sv and zh_hk columns are kept in the table but never drawn, so the
fonts do not cover them. The copy component's model sources also make text themselves (dates): their string literals
count too, the Latin ones (below U+3000: a Chinese literal is never drawn).
"""
import re
from pathlib import Path

MODEL_DIR = Path(__file__).resolve().parent.parent / "components/copy/src/model"
STRING_LITERAL = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
TEXT = r'"((?:[^"\\]|\\.)*)"'
# COPY(id, "sv", "zh_hk", "en")
NAMED_ROW = re.compile(r'^\s*COPY\(\s*(\w+)\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*,\s*' + TEXT + r'\s*\)', re.M)


def read_en_text(path: str) -> str:
    """The en column's text, every row."""
    rows = NAMED_ROW.findall(open(path, encoding="utf-8").read())
    if not rows:
        raise SystemExit(f"copy_chars: no COPY rows in {path}")
    return "".join(en for _, _, _, en in rows)


def read_generated_text() -> str:
    """The Latin characters of the string literals of the copy component's model sources: the words it puts together."""
    text = "".join("".join(STRING_LITERAL.findall(path.read_text(encoding="utf-8")))
                   for path in sorted(MODEL_DIR.glob("*.cpp")))
    return "".join(ch for ch in text if ord(ch) < 0x3000)


def read_tag_codes(path: str) -> str:
    """The en column's characters from U+3000 on (the Japanese tags), as lv_font_conv's range argument "0x4FC2,0x6570"."""
    return ",".join(f"0x{code:X}" for code in sorted({ord(ch) for ch in read_en_text(path) if ord(ch) >= 0x3000}))
