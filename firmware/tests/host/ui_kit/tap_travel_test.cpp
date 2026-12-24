// The tap guard's travel (ui_kit/tap_travel.h; final review M2, M3): the farthest a press went from its first point.
#include <doctest/doctest.h>

#include "ui_kit/tap_travel.h"

namespace {

constexpr int32_t kSlop = 16;

}  // namespace

TEST_CASE("a press that stays within the slop is a tap") {
  ui_kit::TapTravel travel;
  ui_kit::note_tap_read(travel, true, 100, 100);
  ui_kit::note_tap_read(travel, true, 110, 95);
  ui_kit::note_tap_read(travel, false, 115, 100);
  CHECK(travel.farthest_px == 15);
  CHECK_FALSE(ui_kit::is_tap_drag(travel, kSlop));
}

TEST_CASE("a press that lifts kTapSlopPx away is a drag") {
  ui_kit::TapTravel travel;
  ui_kit::note_tap_read(travel, true, 100, 100);
  ui_kit::note_tap_read(travel, false, 100, 116);  // the lift's own point counts
  CHECK(ui_kit::is_tap_drag(travel, kSlop));
}

TEST_CASE("a drag out and back to where it began is still a drag (M2)") {
  ui_kit::TapTravel travel;
  ui_kit::note_tap_read(travel, true, 100, 100);
  ui_kit::note_tap_read(travel, true, 100, 140);
  ui_kit::note_tap_read(travel, true, 100, 104);
  ui_kit::note_tap_read(travel, false, 100, 102);
  CHECK(travel.farthest_px == 40);
  CHECK(ui_kit::is_tap_drag(travel, kSlop));
}

TEST_CASE("only a new press moves the start: reads while pressed never do (M3)") {
  ui_kit::TapTravel travel;
  ui_kit::note_tap_read(travel, true, 100, 100);
  ui_kit::note_tap_read(travel, true, 160, 100);  // LVGL presses a new object here: the start stays
  ui_kit::note_tap_read(travel, false, 165, 100);
  CHECK(travel.start_x == 100);
  CHECK(ui_kit::is_tap_drag(travel, kSlop));
  // The next press starts afresh at its own first point.
  ui_kit::note_tap_read(travel, false, 10, 10);  // reads while up change nothing
  CHECK(ui_kit::is_tap_drag(travel, kSlop));
  ui_kit::note_tap_read(travel, true, 20, 20);
  CHECK(travel.start_x == 20);
  CHECK(travel.farthest_px == 0);
  CHECK_FALSE(ui_kit::is_tap_drag(travel, kSlop));
}
