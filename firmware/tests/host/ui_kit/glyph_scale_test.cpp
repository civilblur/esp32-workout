// How the CJK fallback scales and places a Unifont glyph beside Saira (ui_kit/model/glyph_scale.h).
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/model/glyph_scale.h"

using ui_kit::get_scaled_width_px;
using ui_kit::LineMetrics;
using ui_kit::scale_glyph;

namespace {

// A 16 × 16 glyph (2 bytes a row) with only the pixels (x, y) given set.
std::array<uint8_t, 32> make_wide(std::initializer_list<std::pair<int, int>> pixels) {
  std::array<uint8_t, 32> rows{};
  for (const auto& [x, y] : pixels) rows[static_cast<size_t>(y * 2 + x / 8)] |= static_cast<uint8_t>(0x80u >> (x % 8));
  return rows;
}

std::vector<uint8_t> scale(std::span<const uint8_t> rows, int32_t source_width_px, int32_t size_px) {
  const int32_t width = get_scaled_width_px(source_width_px, size_px);
  std::vector<uint8_t> out(static_cast<size_t>(width * size_px), 0xAA);
  scale_glyph(rows, source_width_px, size_px, out, static_cast<uint32_t>(width));
  return out;
}

}  // namespace

TEST_CASE("a glyph's width follows its size: 16 px wide cells stay square, 8 px ones half") {
  CHECK(get_scaled_width_px(16, 16) == 16);
  CHECK(get_scaled_width_px(16, 24) == 24);
  CHECK(get_scaled_width_px(8, 24) == 12);
  CHECK(get_scaled_width_px(8, 20) == 10);
  CHECK(get_scaled_width_px(16, 20) == 20);
}

TEST_CASE("at 16 px the pixels are copied as they are") {
  const auto rows = make_wide({{0, 0}, {15, 0}, {7, 9}, {15, 15}});
  const std::vector<uint8_t> out = scale(rows, 16, 16);
  for (int y = 0; y < 16; ++y) {
    for (int x = 0; x < 16; ++x) {
      const bool is_set = (x == 0 && y == 0) || (x == 15 && y == 0) || (x == 7 && y == 9) || (x == 15 && y == 15);
      INFO("x ", x, " y ", y);
      CHECK(out[static_cast<size_t>(y * 16 + x)] == (is_set ? 255 : 0));
    }
  }
}

TEST_CASE("at 32 px each pixel becomes 2 × 2; at 24 px each is 2 × 2 at 1.5 px steps, every stroke one weight") {
  const auto rows = make_wide({{1, 1}});
  const std::vector<uint8_t> doubled = scale(rows, 16, 32);
  CHECK(doubled[2 * 32 + 2] == 255);
  CHECK(doubled[3 * 32 + 3] == 255);
  CHECK(doubled[1 * 32 + 1] == 0);
  CHECK(doubled[4 * 32 + 4] == 0);
  // Source pixel 1 starts at floor(1.5) = 1 and is 2 px: output 1 and 2.
  const std::vector<uint8_t> snapped = scale(rows, 16, 24);
  CHECK(snapped[1 * 24 + 1] == 255);
  CHECK(snapped[2 * 24 + 2] == 255);
  CHECK(snapped[0] == 0);
  CHECK(snapped[3 * 24 + 3] == 0);
  CHECK(std::all_of(snapped.begin(), snapped.end(), [](uint8_t value) { return value == 0 || value == 255; }));
}

TEST_CASE("at 24 px a vertical stroke is 2 px wide in every column it falls on, and a 1 px gap stays open") {
  for (int source_x = 0; source_x < 14; ++source_x) {
    const auto rows = make_wide({{source_x, 5}, {source_x + 2, 5}});  // two strokes, one source pixel apart
    const std::vector<uint8_t> out = scale(rows, 16, 24);
    const size_t row = 7 * 24;  // the first output row of source row 5: floor(5 × 1.5)
    int32_t lit = 0;
    int32_t gaps = 0;
    for (int x = 0; x < 24; ++x) {
      lit += out[row + static_cast<size_t>(x)] == 255 ? 1 : 0;
      gaps += x > 0 && x < 23 && out[row + static_cast<size_t>(x)] == 0 && out[row + static_cast<size_t>(x) - 1] == 255 &&
                      out[row + static_cast<size_t>(x) + 1] == 255
                  ? 1
                  : 0;
    }
    INFO("source x ", source_x);
    CHECK(lit == 4);
    CHECK(gaps == 1);
  }
}

TEST_CASE("off the multiples of 8 a box filter shares a pixel's edges (anti-aliased)") {
  // At 20 px source pixel 1 spans 1.25–2.5 px: output pixel 1 is 3/4 covered across and down, pixel 2 half and half.
  const auto rows = make_wide({{1, 1}});
  const std::vector<uint8_t> out = scale(rows, 16, 20);
  CHECK(out[1 * 20 + 1] == 143);  // 0.75 × 0.75
  CHECK(out[2 * 20 + 2] == 64);   // 0.5 × 0.5
  CHECK(out[3 * 20 + 3] == 0);
}

TEST_CASE("a filled glyph stays filled at every size, a narrow one too") {
  std::array<uint8_t, 32> full{};
  full.fill(0xFF);
  for (const int32_t size : {12, 16, 20, 24, 28, 32, 48}) {
    for (const int32_t source_width : {8, 16}) {
      const std::vector<uint8_t> out = scale(std::span(full).first(static_cast<size_t>(source_width * 2)), source_width,
                                             size);
      INFO("size ", size, " width ", source_width);
      CHECK(std::all_of(out.begin(), out.end(), [](uint8_t value) { return value == 255; }));
    }
  }
}

TEST_CASE("a wide glyph centres between the accented capitals and the descenders, inside the line box") {
  // Saira 16 in its 22 px line (font_body): baseline 5 px up, Ö 15 px above it, g 4 px below.
  const LineMetrics body{.line_height = 22, .base_line = 5, .top_px = 15, .bottom_px = -4};
  CHECK(ui_kit::get_wide_descent_px(body, 16) == 8 - (15 - 4) / 2);  // 3: from 3 below to 13 above the baseline
  CHECK(ui_kit::get_narrow_descent_px(body, 16) == 2);              // Unifont's own baseline
  // A cell too tall for the room above the baseline is moved down, never below the line box.
  const LineMetrics tight{.line_height = 26, .base_line = 6, .top_px = 18, .bottom_px = -5};
  CHECK(ui_kit::get_wide_descent_px(tight, 26) == 6);
  CHECK(ui_kit::get_narrow_descent_px(tight, 24) == 4);  // 3 preferred, 24 - 20 needed
}
