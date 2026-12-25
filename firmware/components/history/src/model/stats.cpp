#include "history/model/stats.h"

#include <algorithm>
#include <array>
#include <tuple>

#include "history/model/training_days.h"
#include "session/model/session_rules.h"

namespace history {
namespace {

constexpr int32_t kMaxWeeks = 520;       // ALL's cap (R21)
constexpr size_t kMaxSessionPoints = 100;  // more sessions: one point per month

struct CountedSet {
  const session::LoggedSet* set;
  const session::Session* session;
  const exercises::Exercise* exercise;
  int32_t day;  // its session's
};

// One pass over the sets, with the counted sessions found once: STATS reruns on every switch tap.
std::vector<CountedSet> find_counted_sets(const TrainingState& state) {
  const std::vector<const session::Session*> sessions = find_counted_sessions(state);
  std::vector<CountedSet> counted;
  for (const session::LoggedSet& set : state.sets) {
    if (set.is_hidden) continue;
    const auto found = std::ranges::lower_bound(sessions, set.session_id, {}, &session::Session::id);
    if (found == sessions.end() || (*found)->id != set.session_id) continue;
    const exercises::Exercise* exercise = state.find_exercise(set.exercise_id);
    if (exercise == nullptr) continue;
    counted.push_back({&set, *found, exercise, calendar::to_day_number(session::get_session_day(**found))});
  }
  return counted;
}

int32_t get_first_training_day(const std::vector<CountedSet>& sets) {
  int32_t first = kNoTrainingDay;
  for (const CountedSet& counted : sets) first = std::min(first, counted.day);
  return first;
}

// One session of one exercise.
struct SessionTop {
  journal::RecordId session_id;
  int64_t first_logged_ms;
  int64_t top_logged_ms;
  TopSetPoint point;
};

// Heavier, then more reps, then logged earlier.
bool is_better_set(const TopSetPoint& a, int64_t a_logged_ms, const TopSetPoint& b, int64_t b_logged_ms) {
  return std::tie(a.weight_g, a.reps, b_logged_ms) > std::tie(b.weight_g, b.reps, a_logged_ms);
}

// Every session of the exercise in time order (R46), with the bests marked over all of it.
std::vector<SessionTop> find_session_tops(const std::vector<CountedSet>& sets, const journal::RecordId& exercise_id) {
  std::vector<const CountedSet*> own;
  for (const CountedSet& counted : sets) {
    if (counted.set->exercise_id == exercise_id) own.push_back(&counted);
  }
  std::ranges::stable_sort(own, {}, [](const CountedSet* counted) { return counted->session->id; });

  std::vector<SessionTop> tops;
  for (const CountedSet* counted : own) {
    const session::LoggedSet& set = *counted->set;
    const TopSetPoint point{.day = counted->day, .weight_g = set.weight_g, .reps = set.reps};
    if (tops.empty() || tops.back().session_id != set.session_id) {
      tops.push_back({set.session_id, set.logged_at_ms, set.logged_at_ms, point});
      continue;
    }
    SessionTop& top = tops.back();
    top.first_logged_ms = std::min(top.first_logged_ms, set.logged_at_ms);
    if (is_better_set(point, set.logged_at_ms, top.point, top.top_logged_ms)) {
      top.point = point;
      top.top_logged_ms = set.logged_at_ms;
    }
  }
  std::ranges::sort(tops, [](const SessionTop& a, const SessionTop& b) {
    return std::tie(a.point.day, a.first_logged_ms, a.session_id) <
           std::tie(b.point.day, b.first_logged_ms, b.session_id);
  });

  std::optional<int32_t> heaviest;
  for (SessionTop& top : tops) {
    top.point.is_best = heaviest && top.point.weight_g > *heaviest;
    heaviest = std::max(heaviest.value_or(top.point.weight_g), top.point.weight_g);
  }
  return tops;
}

int32_t get_month_start(int32_t day_number) {
  calendar::Date date = calendar::from_day_number(day_number);
  date.day = 1;
  return calendar::to_day_number(date);
}

// The month's top set, on its first day; a best when any session in it was. sessions: in time order.
std::vector<TopSetPoint> group_by_month(const std::vector<SessionTop>& sessions) {
  std::vector<SessionTop> months;
  for (SessionTop session : sessions) {
    session.point.day = get_month_start(session.point.day);
    if (months.empty() || months.back().point.day != session.point.day) {
      months.push_back(session);
      continue;
    }
    SessionTop& month = months.back();
    const bool is_best = month.point.is_best || session.point.is_best;
    if (is_better_set(session.point, session.top_logged_ms, month.point, month.top_logged_ms)) month = session;
    month.point.is_best = is_best;
  }
  std::vector<TopSetPoint> points;
  for (const SessionTop& month : months) points.push_back(month.point);
  return points;
}

}  // namespace

RangeDays get_range_days(StatsRange range, const calendar::Date& today, int32_t first_training_day) {
  const int32_t this_week = get_week_start(today);
  const auto weeks_back = [&](int32_t weeks) { return this_week - 7 * (weeks - 1); };
  int32_t first = this_week;
  switch (range) {
    case StatsRange::weeks_4:
      first = weeks_back(4);
      break;
    case StatsRange::weeks_12:
      first = weeks_back(12);
      break;
    case StatsRange::year_1:
      first = weeks_back(52);
      break;
    case StatsRange::all:
      if (first_training_day < this_week) {
        first = std::max(get_week_start(calendar::from_day_number(first_training_day)), weeks_back(kMaxWeeks));
      }
      break;
  }
  return {.first_day = first, .last_day = this_week + 6};
}

ExerciseStats get_exercise_stats(const TrainingState& state, const journal::RecordId& exercise_id, StatsRange range,
                                 const calendar::Date& today) {
  const std::vector<CountedSet> sets = find_counted_sets(state);
  const RangeDays days = get_range_days(range, today, get_first_training_day(sets));
  std::vector<SessionTop> sessions = find_session_tops(sets, exercise_id);
  std::erase_if(sessions, [&](const SessionTop& top) {
    return top.point.day < days.first_day || top.point.day > days.last_day;
  });

  ExerciseStats stats;
  stats.session_count = static_cast<int32_t>(sessions.size());
  if (sessions.size() > kMaxSessionPoints) {
    stats.points = group_by_month(sessions);
  } else {
    for (const SessionTop& session : sessions) stats.points.push_back(session.point);
  }
  for (const TopSetPoint& point : stats.points) {
    // A tie on weight and reps goes to the later point.
    if (!stats.top || std::tie(point.weight_g, point.reps) >= std::tie(stats.top->weight_g, stats.top->reps)) {
      stats.top = point;
    }
  }
  if (stats.points.size() >= 2) stats.change_g = stats.points.back().weight_g - stats.points.front().weight_g;
  return stats;
}

std::vector<GroupStats> get_muscle_stats(const TrainingState& state, StatsRange range, const calendar::Date& today) {
  const std::vector<CountedSet> sets = find_counted_sets(state);
  const int32_t this_week = get_week_start(today);
  // The average's complete weeks: the range's count of them before this one (ALL: since the first training day).
  int32_t week_count = 0;
  switch (range) {
    case StatsRange::weeks_4:
      week_count = 4;
      break;
    case StatsRange::weeks_12:
      week_count = 12;
      break;
    case StatsRange::year_1:
      week_count = 52;
      break;
    case StatsRange::all:
      week_count = (this_week - get_range_days(range, today, get_first_training_day(sets)).first_day) / 7;
      break;
  }

  std::vector<GroupStats> rows(exercises::kMuscleGroupCount);
  std::array<int32_t, exercises::kMuscleGroupCount> main_sets{};  // in the average's weeks
  for (size_t i = 0; i < rows.size(); ++i) rows[i].group = static_cast<exercises::MuscleGroup>(i);
  for (const CountedSet& counted : sets) {
    if (counted.day >= this_week) continue;
    const bool is_last = counted.day >= this_week - 7;
    const bool is_averaged = counted.day >= this_week - 7 * week_count;
    const auto primary = static_cast<size_t>(counted.exercise->primary);
    if (is_last) ++rows[primary].last_main;
    if (is_averaged) ++main_sets[primary];
    if (!is_last) continue;
    std::array<bool, exercises::kMuscleGroupCount> seen{};
    seen[primary] = true;
    for (const exercises::MuscleGroup group : counted.exercise->secondary) {
      const auto i = static_cast<size_t>(group);
      if (!seen[i]) ++rows[i].last_helping;
      seen[i] = true;
    }
  }
  if (week_count > 0) {
    for (size_t i = 0; i < rows.size(); ++i) {
      rows[i].average_main_x10 = (main_sets[i] * 10 + week_count / 2) / week_count;
    }
  }
  return rows;
}

std::vector<journal::RecordId> get_stats_exercises(const TrainingState& state, const routines::Routine* next_routine,
                                                   int32_t next_variant) {
  std::vector<const exercises::Exercise*> left;
  for (const CountedSet& counted : find_counted_sets(state)) left.push_back(counted.exercise);
  std::ranges::sort(left, [](const exercises::Exercise* a, const exercises::Exercise* b) {
    return std::tie(a->name, a->id) < std::tie(b->name, b->id);
  });
  const auto repeats = std::ranges::unique(left);
  left.erase(repeats.begin(), repeats.end());

  std::vector<journal::RecordId> ids;
  if (next_routine != nullptr) {
    for (const routines::SessionItem& item : routines::get_session_items(*next_routine, next_variant)) {
      const auto found = std::ranges::find(left, item.entry.exercise_id, &exercises::Exercise::id);
      if (found == left.end()) continue;
      ids.push_back((*found)->id);
      left.erase(found);
    }
  }
  for (const exercises::Exercise* exercise : left) ids.push_back(exercise->id);
  return ids;
}

}  // namespace history
