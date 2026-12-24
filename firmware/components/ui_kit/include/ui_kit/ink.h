#pragma once
// What a glyph draws (its ink), as pure numbers: the Resväg route line's gaps are measured between what is drawn, not
// between the icons' square boxes (owner 2026-12-10), and the big countdown centres its lines on their ink (owner
// 2026-12-11). The LVGL side reads each glyph's descriptor (lv_font_get_glyph_dsc) and calls these; no LVGL here, so
// the host tests check the sums.
#include <cstdint>
#include <optional>
#include <span>

namespace ui_kit {

// One glyph as its font describes it (lv_font_glyph_dsc_t's ofs_x, box_w, ofs_y, box_h) and its advance (kerning
// included): its drawn box starts ofs_x after the pen, box_w wide; its bottom sits ofs_y above the baseline, box_h tall.
// is_on_cap_line: a capital or a digit (A-Z, 0-9), whose top is the font's cap height.
struct GlyphInk {
  int32_t advance = 0;
  int32_t ofs_x = 0;
  int32_t box_w = 0;
  int32_t ofs_y = 0;
  int32_t box_h = 0;
  bool is_on_cap_line = false;
};

// A drawn box, its edges inclusive.
struct InkBox {
  int32_t x1 = 0;
  int32_t y1 = 0;
  int32_t x2 = 0;
  int32_t y2 = 0;
};

// A line's drawn box from its glyphs laid on their advances, letter_space after each (x from the line's start, y from
// its top; the baseline line_height - base_line down); nullopt when nothing draws (spaces only, or no glyphs). Down the
// line it is the letters' body (owner 2026-12-13, "Gå" sat low in the ring): with a capital or digit in the line, its
// top is the highest of their tops (the cap line), so a mark above it (å's ring, the dots of ä) does not count. A line
// without one (Chinese, "min") counts its whole ink.
std::optional<InkBox> get_line_ink(std::span<const GlyphInk> glyphs, int32_t line_height, int32_t base_line,
                                   int32_t letter_space);

// An icon trimmed to its ink: the label box_w wide, its text moved by pad_left (-ofs_x), so what is drawn starts at the
// label's left edge. A glyph that draws nothing keeps its advance, unmoved.
struct IconTrim {
  int32_t width = 0;
  int32_t pad_left = 0;
};
IconTrim get_icon_trim(const GlyphInk& glyph);

// The shift that puts the middle of [low, high] on the middle of [from, to] (both inclusive), rounded half away from 0.
int32_t get_centring_shift(int32_t from, int32_t to, int32_t low, int32_t high);

// The big countdown's ring block (spec §8): the shift down that puts the middle of its lines' ink (the top of the first
// to the bottom of the last; lines top to bottom, in the ring's coordinates) on the ring's middle, then moves it down
// by what a line too wide at the top needs for its top corners to clear allowed_r px from the ring's centre (the
// ring-clearance rule; "距離出門" in the 254 ring). 0 without lines.
int32_t get_ring_block_shift(InkBox ring, std::span<const InkBox> lines, double allowed_r);

}  // namespace ui_kit
