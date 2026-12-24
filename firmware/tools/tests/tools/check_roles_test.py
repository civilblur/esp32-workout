#!/usr/bin/env python3
"""tools/check_roles.py fails on a raw colour outside the token headers, and only there."""
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import check_roles  # noqa: E402

BAD = ("constexpr Hue kBlue{0x3D9BFF, 0x0066E6};", "auto c = lv_color_hex(0x123);", "auto c = lv_color_make(1, 2, 3);")
GOOD = ("constexpr uint32_t kMask = 0xFF;", "const uint32_t journal_at = 0xb000000;", "// was 0x3D9BFF",
        "const lv_color_t c = to_color(rgb);")


def main() -> int:
    failures = []
    with tempfile.TemporaryDirectory() as temp:
        check_roles.REPO = Path(temp)
        path = Path(temp) / "sample.cpp"
        for line, want in [(line, True) for line in BAD] + [(line, False) for line in GOOD]:
            path.write_text(line + "\n", encoding="utf-8")
            if bool(check_roles.check_file(path)) != want:
                failures.append(f"{'missed' if want else 'wrongly failed'}: {line}")
    for failure in failures:
        print(failure)
    print(f"check_roles_test: {'ok' if not failures else str(len(failures)) + ' failed'}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
