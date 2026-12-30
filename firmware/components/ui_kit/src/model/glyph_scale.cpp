#include "ui_kit/model/glyph_scale.h"

#include <algorithm>

#include "ui_kit/model/glyph_table.h"

namespace ui_kit {
namespace {

constexpr int32_t kUnifontBaselineRows = 2;  // Unifont's baseline: two rows above the cell's bottom

// The overlap of [a, a + a_length) and [b, b + b_length).
int32_t get_overlap(int32_t a, int32_t a_length, int32_t b, int32_t b_length) {
  return std::max<int32_t>(0, std::min(a + a_length, b + b_length) - std::max(a, b));
}

// The descent closest to preferred_px that keeps a size_px cell inside the line box.
int32_t fit_descent_px(const LineMetrics& line, int32_t size_px, int32_t preferred_px) {
  const int32_t ascent_px = line.line_height - line.base_line;
  return std::min(std::max(preferred_px, size_px - ascent_px), line.base_line);
}

}  // namespace

int32_t get_scaled_width_px(int32_t source_width_px, int32_t size_px) {
  return (source_width_px * size_px + kGlyphCellPx / 2) / kGlyphCellPx;
}

namespace {

bool is_source_set(std::span<const uint8_t> rows, int32_t bytes_per_row, int32_t x, int32_t y) {
  return (rows[static_cast<size_t>(y * bytes_per_row + x / 8)] & (0x80u >> (x % 8))) != 0;
}

void snap_glyph(std::span<const uint8_t> rows, int32_t source_width_px, int32_t size_px, std::span<uint8_t> out,
                uint32_t stride) {
  const int32_t width_px = get_scaled_width_px(source_width_px, size_px);
  const int32_t bytes_per_row = source_width_px / 8;
  const int32_t block_px = (size_px + kGlyphCellPx - 1) / kGlyphCellPx;
  for (int32_t y = 0; y < size_px; ++y) std::fill_n(out.data() + static_cast<size_t>(y) * stride, width_px, uint8_t{0});
  for (int32_t source_y = 0; source_y < kGlyphCellPx; ++source_y) {
    const int32_t top = source_y * size_px / kGlyphCellPx;
    for (int32_t source_x = 0; source_x < source_width_px; ++source_x) {
      if (!is_source_set(rows, bytes_per_row, source_x, source_y)) continue;
      const int32_t left = source_x * size_px / kGlyphCellPx;
      for (int32_t y = top; y < std::min(size_px, top + block_px); ++y) {
        std::fill_n(out.data() + static_cast<size_t>(y) * stride + left, std::min(width_px, left + block_px) - left,
                    uint8_t{255});
      }
    }
  }
}

void filter_glyph(std::span<const uint8_t> rows, int32_t source_width_px, int32_t size_px, std::span<uint8_t> out,
                  uint32_t stride) {
  const int32_t width_px = get_scaled_width_px(source_width_px, size_px);
  const int32_t bytes_per_row = source_width_px / 8;
  // Units: a source pixel is width_px (x) or size_px (y) units, an output pixel source_width_px or 16 units, so both
  // grids are whole numbers; an output pixel is source_width_px × 16 units² in all.
  const int32_t area = source_width_px * kGlyphCellPx;
  for (int32_t y = 0; y < size_px; ++y) {
    uint8_t* line = out.data() + static_cast<size_t>(y) * stride;
    for (int32_t x = 0; x < width_px; ++x) {
      int32_t covered = 0;
      const int32_t first_row = y * kGlyphCellPx / size_px;
      const int32_t first_column = x * source_width_px / width_px;
      for (int32_t source_y = first_row; source_y < kGlyphCellPx; ++source_y) {
        const int32_t overlap_y = get_overlap(y * kGlyphCellPx, kGlyphCellPx, source_y * size_px, size_px);
        if (overlap_y == 0) break;
        for (int32_t source_x = first_column; source_x < source_width_px; ++source_x) {
          const int32_t overlap_x = get_overlap(x * source_width_px, source_width_px, source_x * width_px, width_px);
          if (overlap_x == 0) break;
          if (is_source_set(rows, bytes_per_row, source_x, source_y)) covered += overlap_x * overlap_y;
        }
      }
      line[x] = static_cast<uint8_t>((covered * 255 + area / 2) / area);
    }
  }
}

}  // namespace

void scale_glyph(std::span<const uint8_t> rows, int32_t source_width_px, int32_t size_px, std::span<uint8_t> out,
                 uint32_t stride) {
  if (size_px % 8 == 0) {
    snap_glyph(rows, source_width_px, size_px, out, stride);
  } else {
    filter_glyph(rows, source_width_px, size_px, out, stride);
  }
}

int32_t get_wide_descent_px(const LineMetrics& line, int32_t size_px) {
  return fit_descent_px(line, size_px, size_px / 2 - (line.top_px + line.bottom_px) / 2);
}

int32_t get_narrow_descent_px(const LineMetrics& line, int32_t size_px) {
  return fit_descent_px(line, size_px, kUnifontBaselineRows * size_px / kGlyphCellPx);
}

}  // namespace ui_kit
