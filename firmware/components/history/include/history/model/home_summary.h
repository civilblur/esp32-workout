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

struct HomeSummary {
  calendar::Date today;
  int32_t this_week_count = 0;  // training days since Monday
  int32_t weekly_target = 0;
  std::optional<int32_t> days_since_last;  // since the last training day; none without one
  std::vector<HeatMonth> heat_map;
  std::optional<RunningSummary> running;
};

HomeSummary make_home_summary(const TrainingState& state, journal::RecordTime now);

}  // namespace history
