#include "history/model/home_summary.h"

#include <algorithm>

#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"
#include "session/model/session_rules.h"

namespace history {
namespace {

constexpr int64_t kMinuteMs = 60'000;

std::optional<RunningSummary> make_running_summary(const TrainingState& state, int64_t now_ms) {
  const int64_t gap_ms = get_session_gap_ms(state.settings);
  const auto id = session::find_running_session(state.sessions, state.sets, now_ms, gap_ms);
  const session::Session* session = id ? state.find_session(*id) : nullptr;
  if (session == nullptr) return std::nullopt;

  RunningSummary running{.session_id = *id,
                         .routine_id = session->routine_id,
                         .variant_index = session->variant_index};
  int64_t last_ms = 0;
  for (const session::LoggedSet& set : state.sets) {
    if (set.is_hidden || set.session_id != *id) continue;
    ++running.set_count;
    last_ms = std::max(last_ms, set.logged_at_ms);
  }
  running.minutes_since_last_set = static_cast<int32_t>(std::max<int64_t>(0, now_ms - last_ms) / kMinuteMs);
  running.ends_at_ms = last_ms + gap_ms;
  return running;
}

}  // namespace

RunningSummary make_running_summary(const session::LiveState::Session& shown, const TrainingState& state,
                                    int64_t now_ms) {
  RunningSummary running{.session_id = shown.id,
                         .routine_id = shown.routine_id,
                         .variant_index = shown.variant_index,
                         .ends_at_ms = shown.ends_at_ms};
  const auto is_in_group = [&shown](const journal::RecordId& id) {
    return id == shown.id || std::ranges::find(shown.twins, id) != shown.twins.end();
  };
  bool has_last = false;
  for (const session::LoggedSet& set : state.sets) {
    if (set.is_hidden || !is_in_group(set.session_id)) continue;
    ++running.set_count;
    has_last = has_last || set.id == shown.last_set_id;
  }
  if (!has_last) ++running.set_count;  // its last set, not pulled yet
  running.minutes_since_last_set =
      static_cast<int32_t>(std::max<int64_t>(0, now_ms - shown.last_logged_at_ms) / kMinuteMs);
  return running;
}

HomeSummary make_home_summary(const TrainingState& state, journal::RecordTime now, const session::LiveState* shown) {
  HomeSummary summary;
  summary.today = local_time::to_stockholm(now.unix_ms / 1000).date;
  summary.weekly_target = state.settings.weekly_target;

  const std::vector<int32_t> days = get_training_days(state);
  summary.this_week_count = count_this_week(days, summary.today);
  if (!days.empty()) summary.days_since_last = count_days_since(days.back(), summary.today);
  summary.heat_map = make_heat_map(days, summary.today, summary.weekly_target, kHomeHeatWeeks);
  if (shown == nullptr) {
    summary.running = make_running_summary(state, now.unix_ms);
  } else if (shown->session) {
    summary.running = make_running_summary(*shown->session, state, now.unix_ms);
  }
  return summary;
}

}  // namespace history
