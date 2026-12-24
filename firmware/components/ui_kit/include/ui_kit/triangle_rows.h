#pragma once
// A triangle's filled pixels, one row at a time (make_vector_drawing). Pure: the host tests read it.
#include <array>
#include <cstdint>
#include <optional>

namespace ui_kit {

struct PixelPoint {
  float x;
  float y;
};
using PixelTriangle = std::array<PixelPoint, 3>;

struct RowSpan {
  int32_t first;  // column
  int32_t last;
};

// The columns whose middles lie inside the triangle at height `middle` (a pixel row's middle); none when the row
// misses the triangle or passes between two column middles.
std::optional<RowSpan> get_row_span(const PixelTriangle& triangle, float middle);

}  // namespace ui_kit
