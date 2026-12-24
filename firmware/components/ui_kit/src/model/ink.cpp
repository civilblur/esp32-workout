#include "ui_kit/ink.h"

#include <algorithm>
#include <cmath>

namespace ui_kit {

std::optional<InkBox> get_line_ink(std::span<const GlyphInk> glyphs, int32_t line_height, int32_t base_line,
                                   int32_t letter_space) {
  const int32_t baseline = line_height - base_line;
  std::optional<InkBox> ink;
  std::optional<int32_t> cap_top;  // the highest top of a capital or digit
  int32_t pen = 0;
  for (const GlyphInk& glyph : glyphs) {
    if (glyph.box_w > 0 && glyph.box_h > 0) {
      const InkBox box{pen + glyph.ofs_x, baseline - glyph.ofs_y - glyph.box_h, pen + glyph.ofs_x + glyph.box_w - 1,
                       baseline - glyph.ofs_y - 1};
      if (glyph.is_on_cap_line) cap_top = std::min(cap_top.value_or(box.y1), box.y1);
      if (!ink) {
        ink = box;
      } else {
        ink = InkBox{std::min(ink->x1, box.x1), std::min(ink->y1, box.y1), std::max(ink->x2, box.x2),
                     std::max(ink->y2, box.y2)};
      }
    }
    pen += glyph.advance + letter_space;
  }
  if (ink && cap_top) ink->y1 = std::max(ink->y1, *cap_top);
  return ink;
}

IconTrim get_icon_trim(const GlyphInk& glyph) {
  if (glyph.box_w <= 0) return {glyph.advance, 0};
  return {glyph.box_w, -glyph.ofs_x};
}

int32_t get_centring_shift(int32_t from, int32_t to, int32_t low, int32_t high) {
  return static_cast<int32_t>(std::lround(((from + to) - (low + high)) / 2.0));
}

int32_t get_ring_block_shift(InkBox ring, std::span<const InkBox> lines, double allowed_r) {
  if (lines.empty()) return 0;
  int32_t top = lines.front().y1;
  int32_t bottom = lines.front().y2;
  for (const InkBox& line : lines) {
    top = std::min(top, line.y1);
    bottom = std::max(bottom, line.y2);
  }
  const int32_t shift = get_centring_shift(ring.y1, ring.y2, top, bottom);
  // The first line's top corners: how far they pass the circle of allowed_r round the ring's middle, down the ring.
  const InkBox& first = lines.front();
  const double half_width = (first.x2 - first.x1 + 1) / 2.0;
  if (half_width >= allowed_r) return shift;  // it cannot clear at any height: the layout check says so
  const double centre_y = (ring.y1 + ring.y2 + 1) / 2.0;
  const double edge = first.y1 + shift - centre_y;
  if (edge >= 0) return shift;  // the top line sits below the middle: its top corners are not the widest point
  const double room = std::sqrt(allowed_r * allowed_r - half_width * half_width);
  const int32_t nudge = std::max<int32_t>(0, static_cast<int32_t>(std::ceil(-edge - room)));
  return shift + nudge;
}

}  // namespace ui_kit
