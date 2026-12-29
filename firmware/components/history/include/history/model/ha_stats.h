#pragma once
// The stats sensors (GLOSSARY "Stats sensors", REQUIREMENTS T7): the bodies the device posts to Home Assistant's
// POST /api/states/<entity id>. Pure functions; the friendly names come from the copy table (the caller's).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "history/model/training_state.h"
#include "journal/model/record_time.h"

namespace history {

inline constexpr std::string_view kLastSessionSensorPath = "/api/states/sensor.workout_last_session";
inline constexpr std::string_view kWeekSensorPath = "/api/states/sensor.workout_week";

// "2026-12-24T09:41:00+01:00": the Stockholm wall time of the instant, with its offset (ISO 8601).
std::string format_local_iso_time(int64_t unix_ms);

// The last session: the session of the newest counted set (GLOSSARY "Counted"; what makes a training day). State: its
// start; attributes device_class timestamp, routine (its name), variant (its tag, "B1"), each null when the session
// has none, and friendly_name. Empty without one, or when memory ran out.
std::optional<std::string> encode_last_session_state(const TrainingState& state, std::string_view friendly_name);

// Training days this week (since Monday) and the weekly target: state the count, attributes target, fulfilled (the
// count reached the target: GLOSSARY "Fulfilled week") and friendly_name. Empty when memory ran out.
std::string encode_week_state(int32_t training_days, int32_t weekly_target, std::string_view friendly_name);

// Both bodies, as HaStatsSender posts them (reminder/service/ha_stats_sender.h).
struct HaStats {
  std::optional<std::string> last_session;  // none: nothing logged yet
  std::optional<std::string> week;          // none while the clock is not set (no "this week" to count)
};

// The two bodies for the state at `now`.
HaStats make_ha_stats(const TrainingState& state, journal::RecordTime now, std::string_view last_session_name,
                      std::string_view week_name);

}  // namespace history
