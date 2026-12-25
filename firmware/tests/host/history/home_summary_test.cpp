#include "history/model/home_summary.h"

#include <doctest/doctest.h>

#include "history_test_support.h"

using history::make_home_summary;
using journal::RecordTime;
using namespace test_support;

namespace {

constexpr int64_t kMinute = 60'000;

RecordTime at(int64_t unix_ms) { return {unix_ms, false}; }

}  // namespace

TEST_CASE("home_summary.no_history") {
  const auto state = make_seed_state();
  const auto summary = make_home_summary(state, at(make_december_ms(24)));
  CHECK(summary.today == kToday);
  CHECK(summary.this_week_count == 0);
  CHECK(summary.weekly_target == 2);
  CHECK_FALSE(summary.days_since_last.has_value());
  // HOME's 24 weeks (more than its width shows: the heat map keeps the newest that fit): from Monday 13 July.
  CHECK(summary.heat_map.size() == 6);
  size_t weeks = 0;
  for (const auto& month : summary.heat_map) weeks += month.weeks.size();
  CHECK(weeks == history::kHomeHeatWeeks);
  CHECK(history::kHomeHeatWeeks == 24);
  CHECK_FALSE(summary.running.has_value());
}

TEST_CASE("home_summary.week_count_and_days_since_last") {
  auto state = make_seed_state();
  const auto exercise = state.exercises.front().id;
  const auto log = [&](int32_t day) {
    add_set(state, add_session(state, make_december_ms(day)), exercise, make_december_ms(day));
  };
  log(20);  // Sunday: last week
  log(22);
  const auto two_days = make_home_summary(state, at(make_december_ms(24)));
  CHECK(two_days.this_week_count == 1);
  CHECK(two_days.days_since_last == 2);
  log(24);
  const auto today = make_home_summary(state, at(make_december_ms(24, 20)));
  CHECK(today.this_week_count == 2);
  CHECK(today.days_since_last == 0);
  CHECK(today.heat_map.back().weeks.back().is_fulfilled);
  // A clock behind the newest record never reads as negative days.
  CHECK(make_home_summary(state, at(make_december_ms(23))).days_since_last == 0);
}

TEST_CASE("home_summary.today_is_the_local_day") {
  auto state = make_seed_state();
  add_set(state, add_session(state, make_december_ms(23)), state.exercises.front().id, make_december_ms(23));
  // 00:30 in Stockholm is still the 23rd in UTC.
  const auto summary = make_home_summary(state, at(make_december_ms(24, 0, 30)));
  CHECK(summary.today == kToday);
  CHECK(summary.days_since_last == 1);
}

TEST_CASE("home_summary.running_until_the_gap") {
  auto state = make_seed_state();
  const auto& routine = state.routines.front();
  const auto exercise = routine.entries.front().exercise_id;
  const int64_t start = make_december_ms(24, 9);
  const auto id = add_session(state, start, routine.id, 1);
  add_set(state, id, exercise, start);
  add_set(state, id, exercise, start + 3 * kMinute);
  add_set(state, id, exercise, start + 4 * kMinute).is_hidden = true;  // undone

  const int64_t last = start + 3 * kMinute;
  const auto summary = make_home_summary(state, at(last + 12 * kMinute + 59'000));
  REQUIRE(summary.running.has_value());
  CHECK(summary.running->session_id == id);
  CHECK(summary.running->routine_id == routine.id);
  CHECK(summary.running->variant_index == 1);
  CHECK(summary.running->set_count == 2);
  CHECK(summary.running->minutes_since_last_set == 12);
  CHECK(summary.running->ends_at_ms == last + 120 * kMinute);

  CHECK(make_home_summary(state, at(last + 120 * kMinute - 1000)).running.has_value());
  CHECK_FALSE(make_home_summary(state, at(last + 120 * kMinute)).running.has_value());
  CHECK(make_home_summary(state, at(last - kMinute)).running->minutes_since_last_set == 0);
}
