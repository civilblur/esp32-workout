#include "ui_kit/triangle_rows.h"

#include <doctest/doctest.h>

using ui_kit::get_row_span;
using ui_kit::PixelPoint;

namespace {
constexpr ui_kit::PixelTriangle kTriangle{PixelPoint{0, 0}, PixelPoint{10, 0}, PixelPoint{0, 10}};
}

TEST_CASE("triangle_rows.a_row_that_misses_has_no_span") {
  CHECK_FALSE(get_row_span(kTriangle, -0.5f).has_value());
  CHECK_FALSE(get_row_span(kTriangle, 10.5f).has_value());
  CHECK_FALSE(get_row_span(kTriangle, 1000.5f).has_value());
}

TEST_CASE("triangle_rows.a_row_holds_the_columns_whose_middles_are_inside") {
  const auto top = get_row_span(kTriangle, 0.5f);  // x from 0 to 9.5
  REQUIRE(top.has_value());
  CHECK(top->first == 0);
  CHECK(top->last == 8);
  const auto low = get_row_span(kTriangle, 8.5f);  // x from 0 to 1.5
  REQUIRE(low.has_value());
  CHECK(low->first == 0);
  CHECK(low->last == 0);
}

TEST_CASE("triangle_rows.a_row_that_crosses_between_two_middles_has_no_span") {
  CHECK_FALSE(get_row_span(kTriangle, 9.75f).has_value());  // x from 0 to 0.25
}
