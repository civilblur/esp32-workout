#include "ui_kit/triangle_rows.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ui_kit {

std::optional<RowSpan> get_row_span(const PixelTriangle& triangle, float middle) {
  float left = std::numeric_limits<float>::max();
  float right = std::numeric_limits<float>::lowest();
  for (size_t i = 0; i < triangle.size(); ++i) {
    const PixelPoint a = triangle[i];
    const PixelPoint b = triangle[(i + 1) % triangle.size()];
    if ((a.y <= middle) == (b.y <= middle)) continue;
    const float x = a.x + (b.x - a.x) * (middle - a.y) / (b.y - a.y);
    left = std::min(left, x);
    right = std::max(right, x);
  }
  if (left > right) return std::nullopt;  // no edge crosses the row: the limits don't fit an int32_t
  const RowSpan span{static_cast<int32_t>(std::ceil(left - 0.5f)), static_cast<int32_t>(std::ceil(right - 0.5f)) - 1};
  if (span.first > span.last) return std::nullopt;
  return span;
}

}  // namespace ui_kit
