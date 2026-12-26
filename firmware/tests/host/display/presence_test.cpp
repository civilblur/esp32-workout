// Copied from esp32-music-display tests/host/screen_schedule/presence_test.cpp at 63816ace; changed: namespace display;
// is_presence_sensor's case waits for plan 6b.
#include "display/model/presence.h"

#include <doctest/doctest.h>

using display::Presence;

TEST_CASE("to_presence reads on as occupied, off as vacant and anything else as unknown") {
  CHECK(display::to_presence("on") == Presence::occupied);
  CHECK(display::to_presence("off") == Presence::vacant);
  CHECK(display::to_presence("unavailable") == Presence::unknown);
}

TEST_CASE("to_timeout_idle_ms stops the timeout while occupied and counts from the later of vacant and a touch") {
  using display::to_timeout_idle_ms;
  CHECK(to_timeout_idle_ms(Presence::occupied, 0, 900'000) == 0);
  CHECK(to_timeout_idle_ms(Presence::vacant, 60'000, 900'000) == 60'000);  // vacant since a minute
  CHECK(to_timeout_idle_ms(Presence::vacant, 900'000, 5'000) == 5'000);    // touched while vacant
  CHECK(to_timeout_idle_ms(Presence::unknown, 60'000, 900'000) == 60'000);  // unknown a minute ago, while on
}
