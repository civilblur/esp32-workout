#pragma once
// The CJK fallback's glyph table this firmware was built with: its header's table id (the first four bytes of the
// SHA-256 of everything after the header). Written by tools/make_cjk_font.py with
// components/ui_kit/src/ui/fonts/font_cjk.bin; do not edit. start_cjk_font refuses a `fonts` partition with another id
// (an update that wrote only the app, `idf.py app-flash`), so it never draws another table's glyphs.
#include <cstdint>

namespace ui_kit {

inline constexpr uint32_t kCjkTableId = 0x48da4e9f;

}  // namespace ui_kit
