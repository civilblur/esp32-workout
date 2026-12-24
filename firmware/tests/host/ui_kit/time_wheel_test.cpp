#include <cstdint>

#include "doctest/doctest.h"
#include "ui_kit/time_wheel.h"

using ui_kit::from_time_wheel_rows;
using ui_kit::kTimeWheelMinuteRows;
using ui_kit::to_time_wheel_rows;

TEST_CASE("a time wheel picks single minutes: 07:43 round-trips") {
  // Owner 2026-12-13: "only allowing me to choose with 5 min increments"; the schedule and the sleep schedule alike.
  CHECK(kTimeWheelMinuteRows == 60);
  const ui_kit::TimeWheelRows rows = to_time_wheel_rows(7 * 60 + 43);
  CHECK(rows.hour == 7);
  CHECK(rows.minute == 43);
  CHECK(from_time_wheel_rows(rows) == 7 * 60 + 43);
}

TEST_CASE("every minute of the day round-trips, never rounded") {
  for (int32_t minute = 0; minute < 24 * 60; ++minute) {
    CHECK(from_time_wheel_rows(to_time_wheel_rows(minute)) == minute);
  }
}

TEST_CASE("a minute outside the day wraps into it") {
  CHECK(from_time_wheel_rows(to_time_wheel_rows(24 * 60 + 5)) == 5);
  CHECK(from_time_wheel_rows(to_time_wheel_rows(-1)) == 24 * 60 - 1);
}
