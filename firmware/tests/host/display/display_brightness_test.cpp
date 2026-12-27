// Copied from esp32-music-display tests/host/screen_schedule/display_brightness_test.cpp at 63816ace; changed: namespace
// display; the text checks moved to screen_views_test.cpp; the steppers' and the slider's steps are new.
#include <doctest/doctest.h>

#include "board/model/backlight_curve.h"

#include "display/model/display_brightness.h"

using display::kAutoDimPct;
using display::to_backlight_pct;
constexpr display::Presence kNoPresence = display::Presence::unknown;
constexpr int64_t kNoGraceMs = 999'999'999;  // presence unknown all along: the timeout counts from the last touch

TEST_CASE("make_brightness_pct keeps 10 to 100 and reads anything else as 100") {
  CHECK(display::make_brightness_pct(10) == 10);
  CHECK(display::make_brightness_pct(75) == 75);
  CHECK(display::make_brightness_pct(5) == 100);
  CHECK(display::make_auto_dim_s(42) == 0);
  CHECK(display::make_auto_dim_s(30) == 30);
}

TEST_CASE("to_brightness_step_pct puts a slider's value on a 5 % step inside 10 to 100") {
  CHECK(display::to_brightness_step_pct(72) == 70);
  CHECK(display::to_brightness_step_pct(73) == 75);
  CHECK(display::to_brightness_step_pct(3) == 10);
  CHECK(display::to_brightness_step_pct(104) == 100);
}

TEST_CASE("the Auto-dim steppers walk their lists and stop at either end") {
  CHECK(display::step_auto_dim_s(0, 1) == 0);  // Never is the last, as Screen off after's
  CHECK(display::step_auto_dim_s(0, -1) == 10 * 60);
  CHECK(display::step_auto_dim_s(10 * 60, 1) == 0);
  CHECK(display::step_auto_dim_s(15, -1) == 15);
  CHECK(display::step_auto_dim_s(42, -1) == 10 * 60);  // a stored value it doesn't know reads as Never
  CHECK(display::step_dim_by_pct(25, -1) == 25);
  CHECK(display::step_dim_by_pct(50, 1) == 75);
  CHECK(display::step_dim_by_pct(75, 1) == 0);  // Lowest dims the most
  CHECK(display::step_dim_by_pct(0, 1) == 0);
}

TEST_CASE("to_backlight_pct dims after the auto dim time and turns off after the screen timeout") {
  const display::BacklightSettings settings{.timeout_s = 300, .auto_dim_s = 30, .brightness_pct = 75};
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 29'999, 0, 0) == 75);
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 30'000, 0, 0) == kAutoDimPct);
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 300'000, 0, 0) == 0);
}

TEST_CASE("to_dimmed_pct takes a share of the brightness, never below the lowest level, at least one step below") {
  using display::to_dimmed_pct;
  CHECK(to_dimmed_pct(80, 0) == kAutoDimPct);  // LOWEST, the default
  CHECK(to_dimmed_pct(80, 50) == 40);          // the owner's example
  CHECK(to_dimmed_pct(75, 25) == 55);          // 56.25 down to a whole step
  CHECK(to_dimmed_pct(10, 25) == kAutoDimPct);  // at least one step below: the lowest level
  CHECK(to_dimmed_pct(20, 75) == kAutoDimPct);  // never below the lowest
  CHECK(display::make_dim_by_pct(40) == 0);
  const display::BacklightSettings settings{.auto_dim_s = 30, .dim_by_pct = 50, .brightness_pct = 80};
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 30'000, 0, 0) == 40);
}

TEST_CASE("to_dim_fade_pct goes from the brightness to the dimmed level in a minute, even to the eye") {
  using display::kDimFadeMs;
  using display::to_dim_fade_pct;
  CHECK(to_dim_fade_pct(80, 5, 0) == 80);
  CHECK(to_dim_fade_pct(80, 5, kDimFadeMs) == 5);
  CHECK(to_dim_fade_pct(80, 5, kDimFadeMs * 2) == 5);
  const float middle_pct = to_dim_fade_pct(80, 5, kDimFadeMs / 2);
  CHECK(middle_pct > 5);
  CHECK(middle_pct == doctest::Approx(42.5F));  // a straight line in level; the board's curve makes it even to the eye
  // No step stands out in the LED's light, not even at the dark end: under 1.5 % of the light it leaves.
  for (int64_t at_ms = 0; at_ms < kDimFadeMs; at_ms += display::kDimFadeStepMs) {
    const float now_pct = board::to_backlight_power_pct(to_dim_fade_pct(100, 5, at_ms));
    const float next_pct = board::to_backlight_power_pct(to_dim_fade_pct(100, 5, at_ms + display::kDimFadeStepMs));
    REQUIRE(next_pct < now_pct);
    REQUIRE((now_pct - next_pct) / now_pct < 0.015F);
  }
}

TEST_CASE("to_backlight_pct keeps the off hours dark and never dims with auto dim off") {
  const display::BacklightSettings settings{.timeout_s = 0, .auto_dim_s = 0, .brightness_pct = 40};
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 999'999'999, 0, 0) == 40);
  CHECK(to_backlight_pct(settings, false, kNoPresence, kNoGraceMs, 0, 1'000, 0) == 0);
  CHECK(to_backlight_pct(settings, false, kNoPresence, kNoGraceMs, 0, 1'000, 2'000) == 40);  // inside the wake window
}

TEST_CASE("to_backlight_pct lets the sleep hours beat presence and runs no timeout when given none") {
  using display::Presence;
  const display::BacklightSettings settings{.timeout_s = 0, .brightness_pct = 60};  // to_applied_timeout_s gave none
  CHECK(to_backlight_pct(settings, false, Presence::occupied, 0, 0, 1'000, 0) == 0);  // sleep hours win
  CHECK(to_backlight_pct(settings, true, Presence::vacant, 999'999, 999'999, 1'000, 0) == 60);
}

TEST_CASE("to_backlight_pct runs the screen timeout from the room going vacant, never while occupied") {
  using display::Presence;
  const display::BacklightSettings settings{.timeout_s = 300, .brightness_pct = 60};
  CHECK(to_backlight_pct(settings, true, Presence::occupied, 0, 999'999, 0, 0) == 60);
  CHECK(to_backlight_pct(settings, true, Presence::vacant, 299'999, 999'999, 0, 0) == 60);
  CHECK(to_backlight_pct(settings, true, Presence::vacant, 300'000, 999'999, 0, 0) == 0);
  CHECK(to_backlight_pct(settings, true, Presence::unknown, 999'999, 300'000, 0, 0) == 0);  // the last touch
  CHECK(to_backlight_pct(settings, true, Presence::unknown, 299'999, 999'999, 0, 0) == 60);  // just became unknown
}

TEST_CASE("to_applied_timeout_s gives a vacant room Screen off after, 30 s for Never, even while kept on") {
  using display::Presence;
  using display::to_applied_timeout_s;
  CHECK(to_applied_timeout_s(Presence::vacant, 300, false) == 300);
  CHECK(to_applied_timeout_s(Presence::vacant, 300, true) == 300);  // presence has priority over the session hold
  CHECK(to_applied_timeout_s(Presence::vacant, 0, false) == 30);   // Never: the wake window's 30 s
  CHECK(to_applied_timeout_s(Presence::vacant, 0, true) == 30);
  CHECK(to_applied_timeout_s(Presence::occupied, 300, false) == 300);  // occupied: to_timeout_idle_ms stops it
  CHECK(to_applied_timeout_s(Presence::occupied, 300, true) == 0);
  CHECK(to_applied_timeout_s(Presence::unknown, 300, false) == 300);  // unknown: the other rules
  CHECK(to_applied_timeout_s(Presence::unknown, 300, true) == 0);
  CHECK(to_applied_timeout_s(Presence::unknown, 0, false) == 0);
}

TEST_CASE("to_backlight_pct with SLEEP HOURS ONLY dims only in the sleep hours") {
  const display::BacklightSettings settings{
      .auto_dim_s = 30, .brightness_pct = 80, .is_dim_in_sleep_hours_only = true};
  CHECK(to_backlight_pct(settings, true, kNoPresence, kNoGraceMs, 60'000, 0, 0, false) == 80);  // day: never dims
  CHECK(to_backlight_pct(settings, true, display::Presence::occupied, 0, 60'000, 0, 0, true) ==
        kAutoDimPct);  // night, kept on by presence: dims
}
