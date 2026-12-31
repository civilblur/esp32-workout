#pragma once
// What HOME says about the history.
#include <cstdint>
#include <optional>
#include <vector>

#include "calendar/date.h"
#include "history/model/heat_map.h"
#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "journal/model/record_time.h"
#include "session/model/live_state.h"

namespace history {

// GLOSSARY "Running session".
struct RunningSummary {
  journal::RecordId session_id;
  std::optional<journal::RecordId> routine_id;
  int32_t variant_index = -1;
  int32_t set_count = 0;               // its counted sets
  int32_t minutes_since_last_set = 0;  // whole minutes
  int64_t ends_at_ms = 0;              // when it stops running without another set
};

// HOME's heat map: more weeks than its width holds; it shows the newest that fit (DESIGN-LANGUAGE "Heat map": more
// room shows more weeks, never larger squares). 24 weeks of 14 px with month gaps are wider than 440 px.
inline constexpr int32_t kHomeHeatWeeks = 24;

struct HomeSummary {
  calendar::Date today;
  int32_t this_week_count = 0;  // training days since Monday
  int32_t weekly_target = 0;
  std::optional<int32_t> days_since_last;  // since the last training day; none without one
  std::vector<HeatMonth> heat_map;
  std::optional<RunningSummary> running;
};

// The running session from the shown session (what every device shows, its pull not needed): its id, routine,
// variant and end are the shown one's; set_count counts the board's sets of it and its twins (the session screen's
// group), and the shown last set when the board has not pulled it.
RunningSummary make_running_summary(const session::LiveState::Session& shown, const TrainingState& state,
                                    int64_t now_ms);

// `shown`: the shown live state (HOME follows it: none there, no running session); nullptr: the board's own records
// (the boot screen, before the app runs).
HomeSummary make_home_summary(const TrainingState& state, journal::RecordTime now,
                              const session::LiveState* shown = nullptr);

}  // namespace history
