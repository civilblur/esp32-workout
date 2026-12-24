#pragma once
// The time wheel's rows (make_time_picker: an hour wheel and a minute wheel), as pure numbers so the host tests check
// them. Every minute 00–59 is a row (owner 2026-12-13: single minutes, the schedule and the sleep schedule alike), so a
// saved time shows as it is, never rounded.
#include <cstdint>

namespace ui_kit {

inline constexpr int32_t kTimeWheelMinuteStep = 1;
inline constexpr int32_t kTimeWheelMinuteRows = 60 / kTimeWheelMinuteStep;

struct TimeWheelRows {
  int32_t hour = 0;    // 0..23
  int32_t minute = 0;  // the minute wheel's row, 0..kTimeWheelMinuteRows - 1
};

// The rows a minute of the day shows at (wrapped into 0..1439 first).
TimeWheelRows to_time_wheel_rows(int32_t minute_of_day);

// The minute of the day the rows say.
int32_t from_time_wheel_rows(TimeWheelRows rows);

}  // namespace ui_kit
