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

// Reads the table's header and index from store into PSRAM; store must outlive every drawing. false when the store or
// its table is missing or unsound, or PSRAM is full (the fallback then draws nothing and LVGL shows its box). Call
// before the first screen, under the LVGL lock.
bool start_cjk_font(const GlyphStore& store);

// The bytes start_cjk_font keeps (the index and the glyph cache), for the memory notes; 0 before it.
size_t get_cjk_font_bytes();

// Lets label draw CJK: its font becomes its role font with the CJK fallback behind it (body or title; any other role is
// left as it is). Call after making the label (ui_kit::text_cut); set_text keeps it.
void use_cjk_fallback(lv_obj_t* label);

}  // namespace ui_kit
