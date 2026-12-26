// Copied from esp32-music-display tests/host/screen_schedule/screen_timeout_test.cpp at 63816ace; changed: namespace
// display; texts and the toggle out; the stepper is new.
#include <doctest/doctest.h>

#include "display/model/screen_timeout.h"

TEST_CASE("make_timeout_s keeps a listed timeout and reads anything else as always on") {
  CHECK(display::make_timeout_s(300) == 300);
  CHECK(display::make_timeout_s(42) == 0);
}

TEST_CASE("is_screen_idle needs a timeout and that long without a touch") {
  CHECK(display::is_screen_idle(60, 60'000));
  CHECK_FALSE(display::is_screen_idle(60, 59'999));
  CHECK_FALSE(display::is_screen_idle(0, 999'999'999));
}

TEST_CASE("step_timeout_s goes shorter with minus and longer with plus, always on the longest") {
  CHECK(display::step_timeout_s(300, -1) == 60);
  CHECK(display::step_timeout_s(30, -1) == 30);
  CHECK(display::step_timeout_s(120 * 60, 1) == 0);
  CHECK(display::step_timeout_s(0, 1) == 0);
  CHECK(display::step_timeout_s(0, -1) == 120 * 60);
  CHECK(display::step_timeout_s(42, -1) == 120 * 60);  // an unknown value is always on
  CHECK_FALSE(display::can_step_timeout(0, 1));
  CHECK(display::can_step_timeout(0, -1));
  CHECK_FALSE(display::can_step_timeout(30, -1));
}
