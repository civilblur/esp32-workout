// Copied from esp32-music-display tests/host/board/backlight_curve_test.cpp at 63816ace; changed: nothing.
#include "board/model/backlight_curve.h"

#include <doctest/doctest.h>

TEST_CASE("backlight curve: off, the lowest level and full keep their power") {
  CHECK(board::to_backlight_power_pct(0.0F) == doctest::Approx(0.0F));
  CHECK(board::to_backlight_power_pct(5.0F) == doctest::Approx(5.0F));
  CHECK(board::to_backlight_power_pct(100.0F) == doctest::Approx(100.0F));
  CHECK(board::to_backlight_power_pct(150.0F) == doctest::Approx(100.0F));
}

TEST_CASE("backlight curve: levels in between get less power, and more with each level") {
  const float at_40 = board::to_backlight_power_pct(40.0F);
  CHECK(at_40 < 20.0F);
  CHECK(at_40 > board::to_backlight_power_pct(35.0F));
  CHECK(board::to_backlight_power_pct(10.0F) > 5.0F);
}
