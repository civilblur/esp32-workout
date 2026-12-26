// Copied from esp32-music-display components/screen_schedule/include/screen_schedule/model/display_schedule.h at
// 63816ace; changed: namespace display; the text (to_schedule_text) is the copy table's (display/ui/screen_views.h); no
// kScheduleStepMinutes (the wheels turn in whole minutes, owner 2026-12-13 on the sibling projects).
#pragma once

#include <cstdint>
#include <optional>

#include "display/model/presence.h"

namespace display {

inline constexpr int64_t kWakeWindowMs = 30'000;
inline constexpr uint16_t kMinutesPerDay = 24 * 60;

// GLOSSARY "Sleep schedule": off time, on time, enabled. The off range runs from off_minute to on_minute and may cross
// midnight. is_on_while_occupied (STAY ON WHILE SOMEONE IS THERE, its row with a presence sensor, plan 6b): the sleep
// hours give way while the presence sensor says someone is there.
struct DisplaySchedule {
  bool is_enabled = false;
  uint16_t off_minute = 23 * 60;
  uint16_t on_minute = 7 * 60;
  bool is_on_while_occupied = false;

  bool operator==(const DisplaySchedule&) const = default;
};

// On when disabled, when off and on are equal, or when the clock is not set (local_minute nullopt).
bool is_screen_due_on(const DisplaySchedule& schedule, std::optional<uint16_t> local_minute);
// The sleep hours give way: is_on_while_occupied and someone is there (occupied; vacant or unknown never).
bool is_kept_on_by_presence(const DisplaySchedule& schedule, Presence presence);
// On when due on and not idle (no touch for the screen timeout), or inside the wake window. Off hours win over touches.
bool is_backlight_on(bool is_due_on, bool is_idle, int64_t now_ms, int64_t wake_until_ms);
// Whether the schedule keeps the screen off at some hour: enabled, and its two times differ.
bool has_sleep_hours(const DisplaySchedule& schedule);

}  // namespace display
