#pragma once
// The CJK fallback (GLOSSARY "CJK fallback"): GNU Unifont's Chinese, Japanese and Korean glyphs behind Saira, for text
// that does not come from the copy table: the media metadata (a song's title and artist, MUSIC and the session's
// media bar). Every other text stays Saira alone (the screen shows English).
//
// The glyphs live in the `fonts` flash partition (tools/make_cjk_font.py, ui_kit/model/glyph_table.h); only the
// table's index (about 8 KB) and a small cache of glyph bitmaps (about 4.6 KB) are kept, both in PSRAM. A glyph is
// drawn at the size its line asks for (DESIGN-LANGUAGE "Type scale and spacing": body 16 px, title 24 px;
// ui_kit/model/glyph_scale.h), centred between the line's accented capitals and its descenders.
//
// What shows: Saira's glyph when it has one; else the table's; else nothing for an emoji beyond the first plane, and
// U+FFFD (the replacement character, a dotted square: tools/make_cjk_font.py) for any other character in neither. Before start_cjk_font, or when it failed,
// LVGL's box shows instead.
#include "lvgl.h"
#include "ui_kit/port/glyph_store.h"

namespace ui_kit {

// How start_cjk_font went; anything but started leaves the fallback without glyphs (LVGL shows its box).
enum class CjkFontStart {
  started,
  unreadable,   // no `fonts` partition, or its header does not read
  unsound,      // not a version 2 table, a broken index, or cut short (its last byte does not read)
  other_table,  // a sound table, but not the one this firmware was built with (ui_kit/cjk_table_id.h): the app was
                // updated without the `fonts` partition (`idf.py app-flash`; updates over Wi-Fi write only the app)
  no_memory,    // no PSRAM for the index or the cache
};

// Reads the table's header and index from store into PSRAM; store must outlive every drawing. Call before the first
// screen, under the LVGL lock.
CjkFontStart start_cjk_font(const GlyphStore& store);

// The words for a log line, e.g. "another table than this firmware's (flash the fonts partition)".
const char* to_cjk_font_start_text(CjkFontStart start);

// The bytes start_cjk_font keeps (the index and the glyph cache), for the memory notes; 0 before it.
size_t get_cjk_font_bytes();

// Lets label draw CJK: its font becomes its role font with the CJK fallback behind it (body or title; any other role is
// left as it is). Call after making the label (ui_kit::text_cut); set_text keeps it.
void use_cjk_fallback(lv_obj_t* label);

}  // namespace ui_kit
