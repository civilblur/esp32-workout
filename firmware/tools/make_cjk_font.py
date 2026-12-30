#!/usr/bin/env python3
"""Generates components/ui_kit/src/ui/fonts/font_cjk.bin, the CJK fallback's glyph table, from GNU Unifont.

The media metadata (a song's title and artist) can be Chinese, Japanese or Korean: those labels draw what Saira lacks
from this table (ui_kit/cjk_font.h). Unifont (pinned in tools/font_deps.txt, downloaded into build/fonts/; SIL OFL 1.1,
assets/fonts/Unifont-OFL.txt) has a 16 px tall, 8 or 16 px wide 1 bpp bitmap for every code point of Unicode's first
plane. The table goes to the `fonts` flash partition (partitions.csv; written by the normal flash, CMakeLists.txt),
never into the app image, which is copied into PSRAM at boot (docs/foundations/flash-and-crashes.md). The device reads
one glyph at a time (ui_kit/src/adapter/partition_glyph_store.cpp); the simulator reads this file.

Which glyphs (all of Unifont's CJK would be about 1.05 MB; the partition is 768 KB):
  - Han (U+4E00-U+9FFF): those of GB 2312 (simplified Chinese), JIS X 0208 with the Windows extensions (cp932:
    Japanese kanji) and Big5 level 1 (common traditional Chinese): about 10 500 of Unicode's 20 992.
  - Hangul syllables: all 11 172.
  - Whole blocks: CJK punctuation, hiragana, katakana (U+3000-U+30FF), Hangul compatibility jamo, katakana extensions,
    enclosed CJK (U+3130-U+32FF less Bopomofo and Kanbun), CJK compatibility ideographs (U+F900-U+FAFF), full- and
    halfwidth forms (U+FF00-U+FFEF), and the
    geometric shapes, symbols and dingbats titles use (U+25A0-U+27BF, U+2B00-U+2BFF: ■ ● ◆ ☆ ★ ♪ ♥ ✨ ❤ ⭐).
  - U+FFFD, the replacement character: what a code point in no font draws (ui_kit/cjk_font.h). Drawn here as a
    dotted square in a full-width cell, 1 px dots like the strokes beside it, not Unifont's (a solid half-width block
    with a "?" no one can read at 16 px, which read as a cursor or a fault; UX review 2026-12-29).
  - Default-ignorable code points (zero-width space and joiners, variation selectors) as zero-width glyphs that draw
    nothing, where Unifont draws a dashed box.
Nonspacing marks (Unicode categories Mn, Me: the kana voicing marks U+3099, U+309A of decomposed kana) are drawn over
the character before them, as Unifont places them.

Layout, little-endian (ui_kit/model/glyph_table.h parses it; after esp32-music-display's font_unifont.bin, whose run
index would be 77 KB here, as the chosen Han are scattered):
  header   "CJKT", u32 version (2), u32 block count, u32 mask bytes, u32 bitmap bytes, u32 table id (the first four
           bytes of the SHA-256 of everything after the header, little-endian: the firmware compares it with the id it
           was built with, components/ui_kit/include/ui_kit/cjk_table_id.h, also written here)
  blocks   per block (16 bytes): u32 first code point, u16 span (code points), u8 width px (8, 16; 0 = zero-width),
           u8 flags (1: combining, 2: masked), u32 bitmap offset, u32 mask offset; sorted, not overlapping.
           A plain block has a glyph for each of its code points. A masked block (the Han, the Hangul) has a glyph for
           each code point whose bit is set in its mask, in order.
  masks    per masked block, at its mask offset: ceil(span / 32) u32 words (bit n of word w: code point first + 32w + n),
           then as many u16, the glyphs before each word (so a lookup is one popcount, nothing to compute at start).
  bitmap   each glyph 16 rows top to bottom of 1 (8 px) or 2 (16 px) bytes, most significant bit left, as in the .hex.

Checks the Unifont file against its sha256 in tools/font_deps.txt. Fails when the table no longer fits the `fonts`
partition. To cover more Han, widen HAN_CHARSETS (each glyph is
32 bytes; Big5 level 2 would add about 190 KB, more than is left).

Usage: python3 tools/make_cjk_font.py     (tools/make_fonts.sh runs it last)
"""

import gzip
import hashlib
import struct
import sys
import unicodedata
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
HEX_FILE = REPO / "build/fonts/unifont-18.0.01.hex.gz"
OUTPUT_FILE = REPO / "components/ui_kit/src/ui/fonts/font_cjk.bin"
ID_HEADER = REPO / "components/ui_kit/include/ui_kit/cjk_table_id.h"
FONT_DEPS = REPO / "tools/font_deps.txt"
PARTITIONS = REPO / "partitions.csv"
PARTITION_NAME = "fonts"
MAGIC = b"CJKT"
VERSION = 2
CELL_HEIGHT_PX = 16

HAN = (0x4E00, 0x9FFF)
HANGUL = (0xAC00, 0xD7A3)
# Han in any of these legacy character sets (Python's codecs): (codec, the largest encoded bytes kept or None).
HAN_CHARSETS = [("gb2312", None), ("cp932", None), ("big5", b"\xc6\x7e")]  # big5 up to 0xC67E: level 1
# All 11 172 Hangul syllables (UX review 2026-12-29: KS X 1001's 2 350 left out 똠 of 똠양꿍, and names).
WHOLE_RANGES = [
    (0x25A0, 0x27BF),  # geometric shapes, miscellaneous symbols, dingbats (☆ ♪ ♥ ✨ ❤)
    (0x3000, 0x30FF),  # CJK symbols and punctuation, hiragana, katakana
    (0x3130, 0x318F),  # Hangul compatibility jamo
    (0x31F0, 0x32FF),  # katakana phonetic extensions, enclosed CJK letters and months
    (0x2B00, 0x2BFF),  # miscellaneous symbols and arrows (⭐)
    (0xF900, 0xFAFF),  # CJK compatibility ideographs (﨑 of 山﨑)
    (0xFF00, 0xFFEF),  # halfwidth and fullwidth forms
    (0xFFFD, 0xFFFD),  # the replacement character
]
# Unicode's Default_Ignorable_Code_Point (DerivedCoreProperties.txt), first plane, without U+00AD (Saira has it).
IGNORABLE_RANGES = [
    (0x034F, 0x034F), (0x061C, 0x061C), (0x115F, 0x1160), (0x17B4, 0x17B5), (0x180B, 0x180F), (0x200B, 0x200F),
    (0x202A, 0x202E), (0x2060, 0x206F), (0x3164, 0x3164), (0xFE00, 0xFE0F), (0xFEFF, 0xFEFF), (0xFFA0, 0xFFA0),
    (0xFFF0, 0xFFF8),
]


def make_replacement_bitmap() -> bytes:
    """A 16 × 16 dotted square, 2 px in from each side of the cell, rows 2 to 13 (the kanji's own span). Dotted, not
    solid: a solid square reads as the kanji 口."""
    rows = []
    for y in range(16):
        bits = 0
        if y in (2, 13):
            bits = 0b0010101010101000 if y == 2 else 0b0001010101010100
        elif 2 < y < 13:
            bits = 0b0010000000000000 if y % 2 == 0 else 0b0000000000000100
        rows.append(bits.to_bytes(2, "big"))
    return b"".join(rows)


def is_in(ranges: list[tuple[int, int]], code: int) -> bool:
    return any(first <= code <= last for first, last in ranges)


def is_in_charset(code: int, codec: str, last_bytes: bytes | None = None) -> bool:
    """Whether codec encodes code as one two-byte character (up to last_bytes when given)."""
    try:
        encoded = chr(code).encode(codec)
    except UnicodeEncodeError:
        return False
    return len(encoded) == 2 and (last_bytes is None or encoded <= last_bytes)


def read_pinned_sha256(name: str) -> str:
    for line in FONT_DEPS.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[0] == name:
            return fields[2]
    raise SystemExit(f"make_cjk_font: no {name} in {FONT_DEPS}")


def read_hex(path: Path) -> dict[int, bytes]:
    if not path.exists():
        raise SystemExit(f"make_cjk_font: {path} missing (tools/make_fonts.sh downloads it)")
    if hashlib.sha256(path.read_bytes()).hexdigest() != read_pinned_sha256(path.name):
        raise SystemExit(f"make_cjk_font: {path} is not the file tools/font_deps.txt pins (sha256 differs)")
    glyphs = {}
    with gzip.open(path, "rt", encoding="ascii") as lines:
        for line in lines:
            code, bitmap = line.strip().split(":")
            glyphs[int(code, 16)] = bytes.fromhex(bitmap)
    return glyphs


def get_wanted_codes() -> set[int]:
    codes = {code for first, last in WHOLE_RANGES for code in range(first, last + 1)}
    codes |= {code for code in range(HAN[0], HAN[1] + 1)
              if any(is_in_charset(code, codec, last) for codec, last in HAN_CHARSETS)}
    codes |= set(range(HANGUL[0], HANGUL[1] + 1))
    return codes


def make_glyphs(unifont: dict[int, bytes], wanted: set[int]) -> dict[int, tuple[bytes, bool]]:
    """Returns {code point: (bitmap, is_combining)}; an empty bitmap is a zero-width glyph."""
    ignorable = {code for first, last in IGNORABLE_RANGES for code in range(first, last + 1)}
    glyphs = {}
    for code in sorted((wanted & set(unifont)) | ignorable):
        if code in ignorable:
            glyphs[code] = (b"", False)
            continue
        bitmap = make_replacement_bitmap() if code == 0xFFFD else unifont[code]
        if len(bitmap) not in (CELL_HEIGHT_PX, 2 * CELL_HEIGHT_PX):
            raise SystemExit(f"make_cjk_font: U+{code:04X} is {len(bitmap)} bytes, not an 8×16 or 16×16 glyph")
        glyphs[code] = (bitmap, unicodedata.category(chr(code)) in ("Mn", "Me"))
    if 0xFFFD not in glyphs:
        raise SystemExit("make_cjk_font: no U+FFFD in Unifont")
    return glyphs


def make_blocks(glyphs: dict[int, tuple[bytes, bool]]) -> list[dict]:
    """The masked blocks (the Han, the Hangul) and the plain blocks (consecutive code points of one width and kind),
    sorted by first code point."""
    masked: list[dict] = []
    for first, last in (HAN, HANGUL):
        codes = [code for code in glyphs if first <= code <= last]
        if codes:
            masked.append({"first_code": codes[0], "span": codes[-1] - codes[0] + 1, "width_px": 16,
                           "is_combining": False, "is_masked": True, "codes": codes})
    plain: list[dict] = []
    for code, (bitmap, is_combining) in glyphs.items():
        if any(block["first_code"] <= code < block["first_code"] + block["span"] for block in masked):
            continue
        width_px = len(bitmap) * 8 // CELL_HEIGHT_PX
        last = plain[-1] if plain else None
        if (last is None or code != last["first_code"] + last["span"] or width_px != last["width_px"]
                or is_combining != last["is_combining"] or last["span"] == 0xFFFF):
            last = {"first_code": code, "span": 0, "width_px": width_px, "is_combining": is_combining,
                    "is_masked": False, "codes": []}
            plain.append(last)
        last["span"] += 1
        last["codes"].append(code)
    return sorted(masked + plain, key=lambda block: block["first_code"])


def encode_mask(block: dict) -> bytes:
    word_count = (block["span"] + 31) // 32
    words = [0] * word_count
    for code in block["codes"]:
        index = code - block["first_code"]
        words[index // 32] |= 1 << (index % 32)
    before, counts = 0, []
    for word in words:
        counts.append(before)
        before += bin(word).count("1")
    return struct.pack(f"<{word_count}I", *words) + struct.pack(f"<{word_count}H", *counts)


def encode_table(blocks: list[dict], glyphs: dict[int, tuple[bytes, bool]]) -> bytes:
    index, masks, bitmap = b"", b"", b""
    for block in blocks:
        is_masked = block["is_masked"]
        flags = (1 if block["is_combining"] else 0) | (2 if is_masked else 0)
        mask_offset = len(masks) if is_masked else 0
        if is_masked:
            masks += encode_mask(block)
            masks += b"\0" * (-len(masks) % 4)  # the next mask's words stay aligned
        index += struct.pack("<IHBBII", block["first_code"], block["span"], block["width_px"], flags, len(bitmap),
                             mask_offset)
        bitmap += b"".join(glyphs[code][0] for code in block["codes"])
    body = index + masks + bitmap
    table_id = struct.unpack("<I", hashlib.sha256(body).digest()[:4])[0]
    header = MAGIC + struct.pack("<IIIII", VERSION, len(blocks), len(masks), len(bitmap), table_id)
    return header + body


def write_id_header(table: bytes) -> None:
    table_id = struct.unpack_from("<I", table, 20)[0]
    ID_HEADER.write_text(f"""#pragma once
// The CJK fallback's glyph table this firmware was built with: its header's table id (the first four bytes of the
// SHA-256 of everything after the header). Written by tools/make_cjk_font.py with
// components/ui_kit/src/ui/fonts/font_cjk.bin; do not edit. start_cjk_font refuses a `fonts` partition with another id
// (an update that wrote only the app, `idf.py app-flash`), so it never draws another table's glyphs.
#include <cstdint>

namespace ui_kit {{

inline constexpr uint32_t kCjkTableId = 0x{table_id:08x};

}}  // namespace ui_kit
""", encoding="utf-8")


def read_partition_size(name: str) -> int:
    for line in PARTITIONS.read_text(encoding="utf-8").splitlines():
        fields = [field.strip() for field in line.split("#", 1)[0].split(",")]
        if len(fields) >= 5 and fields[0] == name:
            return int(fields[4], 0)
    raise SystemExit(f"make_cjk_font: no {name} partition in {PARTITIONS}")


def main() -> int:
    glyphs = make_glyphs(read_hex(HEX_FILE), get_wanted_codes())
    blocks = make_blocks(glyphs)
    table = encode_table(blocks, glyphs)
    room = read_partition_size(PARTITION_NAME)
    if len(table) > room:
        raise SystemExit(f"make_cjk_font: {len(table)} bytes do not fit the {room}-byte {PARTITION_NAME} partition")
    OUTPUT_FILE.write_bytes(table)
    write_id_header(table)
    han = sum(1 for code in glyphs if HAN[0] <= code <= HAN[1])
    hangul = sum(1 for code in glyphs if HANGUL[0] <= code <= HANGUL[1])
    print(f"make_cjk_font: {OUTPUT_FILE.relative_to(REPO)}: {len(glyphs)} glyphs ({han} Han, {hangul} Hangul), "
          f"{len(blocks)} blocks, {len(table)} bytes of the {room}-byte {PARTITION_NAME} partition, id "
          f"0x{struct.unpack_from('<I', table, 20)[0]:08x} (Python {sys.version.split()[0]}, Unicode "
          f"{unicodedata.unidata_version})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
