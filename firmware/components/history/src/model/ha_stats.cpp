// The stats sensors' bodies: see history/model/ha_stats.h.
#include "history/model/ha_stats.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "cJSON.h"
#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"
#include "routines/model/routine.h"
#include "shared/model/json.h"

namespace history {
namespace {

constexpr int64_t kDaySeconds = 86'400;

int64_t floor_div(int64_t value, int64_t divisor) { return value / divisor - (value % divisor < 0 ? 1 : 0); }

void add_text_or_null(cJSON* object, const char* key, const std::string& text) {
  cJSON_AddItemToObject(object, key, text.empty() ? cJSON_CreateNull() : cJSON_CreateString(text.c_str()));
}

// {"state": state, "attributes": {…}} as text, the attributes filled by `fill`; empty when memory ran out (a key
// missing).
template <class Fill>
std::string encode_state(const std::string& state, int attribute_count, Fill fill) {
  shared::Json root{cJSON_CreateObject()};
  if (!root) return {};
  cJSON_AddStringToObject(root.get(), "state", state.c_str());
  cJSON* attributes = cJSON_AddObjectToObject(root.get(), "attributes");
  if (attributes == nullptr) return {};
  fill(attributes);
  if (cJSON_GetArraySize(root.get()) != 2 || cJSON_GetArraySize(attributes) != attribute_count) return {};
  return shared::to_json_text(*root);
}

}  // namespace

std::string format_local_iso_time(int64_t unix_ms) {
  const int64_t unix_s = floor_div(unix_ms, 1000);
  const local_time::LocalDateTime local = local_time::to_stockholm(unix_s);
  const int64_t local_s =
      int64_t{calendar::to_day_number(local.date)} * kDaySeconds + int64_t{local.minute_of_day} * 60 + local.second;
  const int64_t offset_min = (local_s - unix_s) / 60;
  const int64_t offset_abs = offset_min < 0 ? -offset_min : offset_min;
  // int casts: int32_t is long on the device (xtensa), and %d wants int.
  char text[40];
  std::snprintf(text, sizeof text, "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", static_cast<int>(local.date.year),
                static_cast<int>(local.date.month), static_cast<int>(local.date.day),
                static_cast<int>(local.minute_of_day / 60), static_cast<int>(local.minute_of_day % 60),
                static_cast<int>(local.second), offset_min < 0 ? '-' : '+', static_cast<int>(offset_abs / 60),
                static_cast<int>(offset_abs % 60));
  return text;
}

std::optional<std::string> encode_last_session_state(const TrainingState& state, std::string_view friendly_name) {
  // The sets are in logged order: the newest counted one names the last session.
  const auto newest = std::find_if(state.sets.rbegin(), state.sets.rend(),
                                   [&](const session::LoggedSet& set) { return is_set_counted(state, set); });
  if (newest == state.sets.rend()) return std::nullopt;
  const session::Session* session = state.find_session(newest->session_id);
  if (session == nullptr) return std::nullopt;  // never: is_set_counted found it
  std::string routine_name;
  std::string variant_tag;
  if (session->routine_id) {
    if (const routines::Routine* routine = state.find_routine(*session->routine_id)) {
      routine_name = routine->name;
      variant_tag = routines::get_variant_tag(*routine, session->variant_index);
    }
  }
  const std::string name(friendly_name);
  std::string text = encode_state(format_local_iso_time(session->started_at_ms), 4, [&](cJSON* attributes) {
    cJSON_AddStringToObject(attributes, "device_class", "timestamp");
    add_text_or_null(attributes, "routine", routine_name);
    add_text_or_null(attributes, "variant", variant_tag);
    cJSON_AddStringToObject(attributes, "friendly_name", name.c_str());
  });
  if (text.empty()) return std::nullopt;
  return text;
}

std::string encode_week_state(int32_t training_days, int32_t weekly_target, std::string_view friendly_name) {
  const std::string name(friendly_name);
  return encode_state(std::to_string(training_days), 3, [&](cJSON* attributes) {
    cJSON_AddNumberToObject(attributes, "target", static_cast<double>(weekly_target));
    cJSON_AddBoolToObject(attributes, "fulfilled", training_days >= weekly_target);
    cJSON_AddStringToObject(attributes, "friendly_name", name.c_str());
  });
}

HaStats make_ha_stats(const TrainingState& state, journal::RecordTime now, std::string_view last_session_name,
                      std::string_view week_name) {
  HaStats stats;
  stats.last_session = encode_last_session_state(state, last_session_name);
  if (!now.is_approximate) {
    // HOME's THIS WEEK (history/model/home_summary.h).
    const calendar::Date today = local_time::to_stockholm(floor_div(now.unix_ms, 1000)).date;
    const int32_t count = count_this_week(get_training_days(state), today);
    std::string week = encode_week_state(count, state.settings.weekly_target, week_name);
    if (!week.empty()) stats.week = std::move(week);
  }
  return stats;
}

}  // namespace history
