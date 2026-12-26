// Copied from esp32-music-display components/screen_schedule/src/model/display_schedule.cpp at 63816ace; changed:
// namespace display; to_schedule_text moved to the copy (display/ui/screen_views.h); has_sleep_hours is new.
#include "display/model/display_schedule.h"

namespace display {

bool is_screen_due_on(const DisplaySchedule& schedule, std::optional<uint16_t> local_minute) {
  if (!has_sleep_hours(schedule) || !local_minute) return true;
  const uint16_t minute = *local_minute;
  const bool is_in_off_range = schedule.off_minute < schedule.on_minute
                                   ? minute >= schedule.off_minute && minute < schedule.on_minute
                                   : minute >= schedule.off_minute || minute < schedule.on_minute;
  return !is_in_off_range;
}

bool is_kept_on_by_presence(const DisplaySchedule& schedule, Presence presence) {
  return schedule.is_on_while_occupied && presence == Presence::occupied;
}

bool is_backlight_on(bool is_due_on, bool is_idle, int64_t now_ms, int64_t wake_until_ms) {
  return (is_due_on && !is_idle) || now_ms < wake_until_ms;
}

bool has_sleep_hours(const DisplaySchedule& schedule) {
  return schedule.is_enabled && schedule.off_minute != schedule.on_minute;
}

}  // namespace display
