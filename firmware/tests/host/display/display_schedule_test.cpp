// Copied from esp32-music-display tests/host/screen_schedule/display_schedule_test.cpp at 63816ace; changed: namespace
// display; the text check moved to screen_views_test.cpp; has_sleep_hours is new.
#include "display/model/display_schedule.h"

#include <doctest/doctest.h>

using display::DisplaySchedule;

TEST_CASE("is_screen_due_on handles a range across midnight") {
  const DisplaySchedule s{true, 23 * 60, 7 * 60};
  CHECK(display::is_screen_due_on(s, 22 * 60 + 59));
  CHECK_FALSE(display::is_screen_due_on(s, 23 * 60));
  CHECK_FALSE(display::is_screen_due_on(s, 3 * 60));
  CHECK(display::is_screen_due_on(s, 7 * 60));
}

TEST_CASE("is_screen_due_on handles a range within one day") {
  const DisplaySchedule s{true, 60, 6 * 60};
  CHECK(display::is_screen_due_on(s, 30));
  CHECK_FALSE(display::is_screen_due_on(s, 60));
  CHECK(display::is_screen_due_on(s, 6 * 60));
}

TEST_CASE("is_screen_due_on stays on when disabled, equal, or unsynced") {
  CHECK(display::is_screen_due_on({false, 23 * 60, 7 * 60}, 3 * 60));
  CHECK(display::is_screen_due_on({true, 8 * 60, 8 * 60}, 8 * 60));
  CHECK(display::is_screen_due_on({true, 23 * 60, 7 * 60}, std::nullopt));
}

TEST_CASE("is_kept_on_by_presence: only when set and someone is there") {
  using display::Presence;
  const DisplaySchedule set{.is_enabled = true, .is_on_while_occupied = true};
  CHECK(display::is_kept_on_by_presence(set, Presence::occupied));
  CHECK_FALSE(display::is_kept_on_by_presence(set, Presence::vacant));
  CHECK_FALSE(display::is_kept_on_by_presence(set, Presence::unknown));
  CHECK_FALSE(display::is_kept_on_by_presence({.is_enabled = true}, Presence::occupied));
}

TEST_CASE("is_backlight_on honours the wake window") {
  CHECK(display::is_backlight_on(false, false, 1000, 1001));
  CHECK_FALSE(display::is_backlight_on(false, false, 1001, 1001));
  CHECK(display::is_backlight_on(true, false, 0, 0));
}

TEST_CASE("is_backlight_on turns off when idle, unless inside the wake window") {
  CHECK_FALSE(display::is_backlight_on(true, true, 1000, 0));
  CHECK(display::is_backlight_on(true, true, 1000, 1001));
}

TEST_CASE("has_sleep_hours: enabled with two different times") {
  CHECK(display::has_sleep_hours({true, 23 * 60, 7 * 60}));
  CHECK_FALSE(display::has_sleep_hours({false, 23 * 60, 7 * 60}));
  CHECK_FALSE(display::has_sleep_hours({true, 8 * 60, 8 * 60}));
}
