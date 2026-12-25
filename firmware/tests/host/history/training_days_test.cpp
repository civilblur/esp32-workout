#include "history/model/training_days.h"

#include <doctest/doctest.h>

#include <vector>

#include "history_test_support.h"

using namespace test_support;

namespace {

int32_t day(int32_t december_day) { return calendar::to_day_number({2026, 12, december_day}); }

}  // namespace

TEST_CASE("training_days.one_per_day_sorted") {
  auto state = make_seed_state();
  const auto exercise = state.exercises.front().id;
  for (const int64_t at : {make_december_ms(22, 18), make_december_ms(20), make_december_ms(22, 8)}) {
    add_set(state, add_session(state, at), exercise, at);
  }
  CHECK(history::get_training_days(state) == std::vector<int32_t>{day(20), day(22)});
}

TEST_CASE("training_days.nothing_counted_is_no_day") {
  auto state = make_seed_state();
  const auto exercise = state.exercises.front().id;
  add_session(state, make_december_ms(19));  // no set
  add_set(state, add_session(state, make_december_ms(20)), exercise, make_december_ms(20)).is_hidden = true;

  // A hidden session with no later set (R22).
  add_set(state, add_session(state, make_december_ms(21)), exercise, make_december_ms(21));
  state.sessions.back().is_hidden = true;
  state.sessions.back().changed_at_ms = make_december_ms(21, 13);
  CHECK(history::get_training_days(state).empty());

  // A set newer than the delete revives it.
  add_set(state, state.sessions.back().id, exercise, make_december_ms(21, 14));
  CHECK(history::get_training_days(state) == std::vector<int32_t>{day(21)});
}

TEST_CASE("training_days.past_midnight") {
  auto state = make_seed_state();
  const auto id = add_session(state, make_december_ms(20, 23, 30));  // Sunday
  add_set(state, id, state.exercises.front().id, make_december_ms(21, 0, 40));
  CHECK(history::get_training_days(state) == std::vector<int32_t>{day(20)});
}

// As the server: a set naming an exercise the device has no record of never counts.
TEST_CASE("training_days.set_without_exercise_never_counts") {
  auto state = make_seed_state();
  const auto session_id = add_session(state, make_december_ms(20));
  add_set(state, session_id, make_id(9999), make_december_ms(20));
  CHECK(history::get_training_days(state).empty());
  CHECK_FALSE(history::is_set_counted(state, state.sets.back()));

  // Nor does it bring a deleted session back, with the session's other sets.
  add_set(state, session_id, state.exercises.front().id, make_december_ms(20));
  state.sessions.back().is_hidden = true;
  state.sessions.back().changed_at_ms = make_december_ms(20, 13);
  add_set(state, session_id, make_id(9999), make_december_ms(20, 14));
  CHECK_FALSE(history::is_session_counted(state, state.sessions.back()));
  CHECK_FALSE(history::is_set_counted(state, state.sets[1]));
  CHECK(history::get_training_days(state).empty());
}

// 00:30 in Stockholm is still the day before in UTC: the session is the new day's.
TEST_CASE("training_days.just_after_local_midnight") {
  auto state = make_seed_state();
  const auto at = make_december_ms(24, 0, 30);
  add_set(state, add_session(state, at), state.exercises.front().id, at);
  CHECK(history::get_training_days(state) == std::vector<int32_t>{day(24)});
  CHECK(history::count_days_since(day(24), {2026, 12, 24}) == 0);
}
