// Copied from esp32-music-display tests/host/screen_schedule/relative_brightness_test.cpp at 63816ace; changed:
// namespace display; the light-off choice is the toggle (no SCREEN AT MOST); the spec's example, the floor and the value
// checks are new.
#include "display/model/relative_brightness.h"

#include <doctest/doctest.h>

using display::LightOffChoice;
using display::RelativeBrightness;
using display::to_relative_pct;

TEST_CASE("to_relative_pct scales the screen inside BRIGHTNESS, full from the light's strongest on") {
  const RelativeBrightness relative{.strongest_pct = 70, .least_pct = 10};
  CHECK(to_relative_pct(relative, 75, 45, true) == 50);
  CHECK(to_relative_pct(relative, 75, 70, true) == 75);
  CHECK(to_relative_pct(relative, 75, 100, true) == 75);
  CHECK(to_relative_pct(relative, 75, 1, true) == 10);
  CHECK(to_relative_pct({.strongest_pct = 70, .least_pct = 40}, 20, 1, true) == 20);  // never above BRIGHTNESS
}

TEST_CASE("a light that is off gives the choice at night and BRIGHTNESS by day") {
  RelativeBrightness relative{.strongest_pct = 70, .least_pct = 10};
  CHECK(display::is_off_with_light(relative, 0, true));
  CHECK_FALSE(display::is_off_with_light(relative, 0, false));
  CHECK_FALSE(display::is_off_with_light(relative, 1, true));
  CHECK(to_relative_pct(relative, 75, 0, false) == 75);
  CHECK(to_relative_pct(relative, 75, 0, true) == 10);  // woken by a touch
  relative.off_choice = LightOffChoice::screen_at_least;
  CHECK(to_relative_pct(relative, 75, 0, true) == 10);
  CHECK_FALSE(display::is_off_with_light(relative, 0, true));
}

TEST_CASE("to_light_reading reads the level, an on/off light as 100 and no real state as nothing") {
  using display::to_light_reading;
  CHECK(to_light_reading("on", "115", "[\"color_temp\",\"xy\"]")->level_pct == 45);
  CHECK(to_light_reading("on", "1", "[\"brightness\"]")->level_pct == 1);  // on is never 0
  CHECK(to_light_reading("off", "", "[\"brightness\"]")->level_pct == 0);
  const auto on_off = to_light_reading("on", "", "[\"onoff\"]");
  CHECK(on_off->level_pct == 100);
  CHECK(on_off->is_on_off_only);
  CHECK_FALSE(to_light_reading("unavailable", "", ""));
}

TEST_CASE("relative brightness defaults and the spec's example") {
  const RelativeBrightness relative;
  CHECK(relative.strongest_pct == 70);
  CHECK(relative.least_pct == 10);
  CHECK(relative.off_choice == LightOffChoice::screen_off);
  CHECK(to_relative_pct({70, 10, LightOffChoice::screen_off}, 75, 45, false) == 50);
}

TEST_CASE("relative brightness stored values outside their range read as the defaults") {
  CHECK(display::make_strongest_pct(1) == 1);
  CHECK(display::make_strongest_pct(100) == 100);
  CHECK(display::make_strongest_pct(0) == 70);
  CHECK(display::make_strongest_pct(101) == 70);
  CHECK(display::make_least_pct(40) == 40);
  CHECK(display::make_least_pct(5) == 10);
  CHECK(display::make_least_pct(101) == 10);
  CHECK(display::make_light_off_choice(true) == LightOffChoice::screen_off);
  CHECK(display::make_light_off_choice(false) == LightOffChoice::screen_at_least);
}

TEST_CASE("relative brightness never puts the screen floor above the brightness") {
  CHECK(display::to_used_least_pct({.least_pct = 40}, 20) == 20);
  CHECK(display::to_used_least_pct({.least_pct = 40}, 75) == 40);
}
