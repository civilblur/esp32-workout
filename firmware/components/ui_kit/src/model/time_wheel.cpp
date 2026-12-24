#include "ui_kit/time_wheel.h"

namespace ui_kit {
namespace {
constexpr int32_t kMinutesPerHour = 60;
constexpr int32_t kMinutesPerDay = 24 * kMinutesPerHour;
}  // namespace

TimeWheelRows to_time_wheel_rows(int32_t minute_of_day) {
  const int32_t wrapped = ((minute_of_day % kMinutesPerDay) + kMinutesPerDay) % kMinutesPerDay;
  return {wrapped / kMinutesPerHour, wrapped % kMinutesPerHour / kTimeWheelMinuteStep};
}

int32_t from_time_wheel_rows(TimeWheelRows rows) {
  return rows.hour * kMinutesPerHour + rows.minute * kTimeWheelMinuteStep;
}

}  // namespace ui_kit
