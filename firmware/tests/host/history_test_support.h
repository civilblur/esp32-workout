#pragma once
// A TrainingState from the seeds, and sessions logged into it at Stockholm wall times.
#include <cstdint>
#include <optional>
#include <vector>

#include "exercises/model/seed_exercises.h"
#include "history/model/training_state.h"
#include "local_time/model/stockholm_time.h"
#include "routines/model/seed_routines.h"

namespace test_support {

// Thursday, 24 December 2026; December days are day numbers of it.
inline constexpr calendar::Date kToday{2026, 12, 24};

inline int64_t make_ms(const calendar::Date& date, int32_t hour = 12, int32_t minute = 0) {
  return local_time::from_stockholm(date, hour * 60 + minute, 0, 0) * 1000;
}
inline int64_t make_december_ms(int32_t day, int32_t hour = 12, int32_t minute = 0) {
  return make_ms({2026, 12, day}, hour, minute);
}

inline journal::RecordId make_id(int number) {
  journal::RecordId id;
  id.bytes[0] = 0xee;
  id.bytes[14] = static_cast<uint8_t>(number >> 8);
  id.bytes[15] = static_cast<uint8_t>(number);
  return id;
}

inline history::TrainingState make_seed_state() {
  history::TrainingState state;
  state.exercises = exercises::make_seed_exercises();
  state.routines = routines::make_seed_routines();
  state.rotation = routines::make_seed_rotation();
  state.settings = history::make_seed_settings();
  return state;
}

inline journal::RecordId add_exercise(history::TrainingState& state, exercises::MuscleGroup primary) {
  const auto id = make_id(static_cast<int>(1000 + state.exercises.size()));
  state.exercises.push_back({.id = id, .primary = primary});
  return id;
}

// A routine with one new exercise per group.
inline journal::RecordId add_routine(history::TrainingState& state,
                                     std::initializer_list<exercises::MuscleGroup> groups) {
  routines::Routine routine;
  routine.id = make_id(static_cast<int>(2000 + state.routines.size()));
  for (const auto group : groups) routine.entries.push_back({.exercise_id = add_exercise(state, group)});
  state.routines.push_back(routine);
  return routine.id;
}

// A session without sets; its day is the Stockholm day of started_ms.
inline journal::RecordId add_session(history::TrainingState& state, int64_t started_ms,
                                     std::optional<journal::RecordId> routine_id = std::nullopt,
                                     int32_t variant_index = -1) {
  const auto id = make_id(static_cast<int>(3000 + state.sessions.size()));
  state.sessions.push_back({.id = id,
                            .routine_id = routine_id,
                            .variant_index = variant_index,
                            .started_at_ms = started_ms,
                            .day = local_time::to_stockholm(started_ms / 1000).date,
                            .changed_at_ms = started_ms});
  return id;
}

inline session::LoggedSet& add_set(history::TrainingState& state, const journal::RecordId& session_id,
                                   const journal::RecordId& exercise_id, int64_t logged_ms) {
  return state.sets.emplace_back(session::LoggedSet{.id = make_id(static_cast<int>(4000 + state.sets.size())),
                                                    .session_id = session_id,
                                                    .exercise_id = exercise_id,
                                                    .logged_at_ms = logged_ms,
                                                    .changed_at_ms = logged_ms});
}

// A session of the routine with one set of every item of the variant.
inline journal::RecordId add_done(history::TrainingState& state, const journal::RecordId& routine_id,
                                  int32_t variant_index, int64_t at_ms) {
  const auto session_id = add_session(state, at_ms, routine_id, variant_index);
  const auto items = routines::get_session_items(*state.find_routine(routine_id), variant_index);
  for (const auto& item : items) add_set(state, session_id, item.entry.exercise_id, at_ms);
  return session_id;
}

// One set of the exercise every Monday from 6 June 2016 to 11 January 2027: more than ALL's 520 weeks, so ALL on
// 17 January 2027 has 121 month points (the server pins the same: server/tests/stats.rs).
inline void add_ten_years_of_mondays(history::TrainingState& state, const journal::RecordId& exercise_id) {
  const int32_t last = calendar::to_day_number({2027, 1, 11});
  for (int32_t day = calendar::to_day_number({2016, 6, 6}); day <= last; day += 7) {
    const int64_t at_ms = make_ms(calendar::from_day_number(day));
    const auto session_id = add_session(state, at_ms);
    add_set(state, session_id, exercise_id, at_ms).weight_g = 60000;
  }
}

}  // namespace test_support
