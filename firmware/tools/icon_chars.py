#!/usr/bin/env python3
"""Reads the icons of components/ui_kit/include/ui_kit/icons.h: each `"\\uXXXX";  // name: …` line.

Checks every name against the Material Symbols codepoints list (the pinned build/fonts/MaterialSymbolsRounded.codepoints)
when one is given, so a wrong code point can't draw another icon. Prints the code points as lv_font_conv wants them
(0xE536,0xEFF6,…), or with --unicodes as fontTools.subset wants them (U+E536,U+EFF6,…).

Usage: python3 tools/icon_chars.py [--unicodes] [codepoints file]
"""
import re
import sys
from pathlib import Path

ICONS_H = Path(__file__).resolve().parent.parent / "components/ui_kit/include/ui_kit/icons.h"
ICON_LINE = re.compile(r'"\\u([0-9A-Fa-f]{4})";\s*//\s*([a-z0-9_]+)')


def read_icons() -> list[tuple[int, str]]:
    """(code point, Material Symbols name) for every icon in icons.h."""
    icons = [(int(code, 16), name) for code, name in ICON_LINE.findall(ICONS_H.read_text(encoding="utf-8"))]
    if not icons:
        raise SystemExit(f"icon_chars: no icons in {ICONS_H}")
    return icons


def check_names(icons: list[tuple[int, str]], codepoints_path: str) -> None:
    known: dict[str, set[int]] = {}
    for line in Path(codepoints_path).read_text(encoding="utf-8").splitlines():
        name, _, code = line.partition(" ")
        if code:
            known.setdefault(name, set()).add(int(code, 16))
    wrong = [f"{name} U+{code:04X}" for code, name in icons if code not in known.get(name, set())]
    if wrong:
        raise SystemExit("icon_chars: not in the codepoints list: " + ", ".join(wrong))


def main() -> int:
    args = sys.argv[1:]
    as_unicodes = "--unicodes" in args
    paths = [arg for arg in args if arg != "--unicodes"]
    icons = read_icons()
    if paths:
        check_names(icons, paths[0])
    codes = sorted({code for code, _ in icons})
    print(",".join((f"U+{code:04X}" if as_unicodes else f"0x{code:04X}") for code in codes))
    return 0


if __name__ == "__main__":
    sys.exit(main())
