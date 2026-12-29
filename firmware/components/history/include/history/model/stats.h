#pragma once
// What the STATS tab shows, counted from the device's own journal exactly as the server counts (server/src/slices/stats/).
// GLOSSARY "Stats", "Range", "Top set", "New best", "Bucket", "Sets per muscle group".
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "calendar/date.h"
#include "exercises/model/muscle_group.h"
#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "routines/model/routine.h"

namespace history {

enum class StatsRange { weeks_4, weeks_12, year_1, all };

// Day numbers (calendar::to_day_number), both inside the range.
struct RangeDays {
  int32_t first_day = 0;
  int32_t last_day = 0;
};

// The first training day when nothing is logged.
inline constexpr int32_t kNoTrainingDay = std::numeric_limits<int32_t>::max();

// Whole Monday weeks ending with today's (R21). ALL starts at the first training day's week, at most 520 weeks.
RangeDays get_range_days(StatsRange range, const calendar::Date& today, int32_t first_training_day);

struct TopSetPoint {
  int32_t day = 0;  // the session's; the month's first day past 100 sessions
  int32_t weight_g = 0;
  int32_t reps = 0;
  bool is_best = false;  // heavier than every earlier session of the whole history
};

struct ExerciseStats {
  int32_t session_count = 0;
  std::optional<TopSetPoint> top;   // the heaviest point in range
  std::optional<int32_t> change_g;  // last minus first point; needs two
  std::vector<TopSetPoint> points;  // oldest first
};

ExerciseStats get_exercise_stats(const TrainingState& state, const journal::RecordId& exercise_id, StatsRange range,
                                 const calendar::Date& today);

struct GroupStats {
  exercises::MuscleGroup group = exercises::MuscleGroup::chest;
  int32_t last_main = 0;     // sets in the last complete week
  int32_t last_helping = 0;  // as a secondary group
  int32_t average_main_x10 = 0;  // main sets per complete week of the range, times ten
};

// One row per muscle group, in E4 order.
std::vector<GroupStats> get_muscle_stats(const TrainingState& state, StatsRange range, const calendar::Date& today);

// The exercises with a counted set: the next routine's first, in its order, then by name.
std::vector<journal::RecordId> get_stats_exercises(const TrainingState& state, const routines::Routine* next_routine,
                                                   int32_t next_variant);

}  // namespace history
