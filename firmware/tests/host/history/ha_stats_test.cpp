// history/model/ha_stats.h: the stats sensors' POST /api/states bodies (REQUIREMENTS T7).
#include "history/model/ha_stats.h"

#include <doctest/doctest.h>

#include "history_test_support.h"

using namespace test_support;

namespace {

constexpr std::string_view kLastName = "Last workout";
constexpr std::string_view kWeekName = "Workouts this week";

// "Routine B" (short name B) with two variants, its one exercise the seed's first.
journal::RecordId add_routine_b(history::TrainingState& state) {
  routines::Routine routine;
  routine.id = make_id(2500);
  routine.name = "Routine B";
  routine.short_name = "B";
  routine.entries.push_back({.exercise_id = state.exercises.front().id});
  routine.variants = {{}, {}};
  state.routines.push_back(routine);
  return routine.id;
}

}  // namespace

TEST_CASE("ha_stats: the week body matches the plan's fixture") {
  CHECK(history::encode_week_state(1, 2, kWeekName) ==
        R"({"state":"1","attributes":{"target":2,"fulfilled":false,"friendly_name":"Workouts this week"}})");
  CHECK(history::encode_week_state(2, 2, kWeekName) ==
        R"({"state":"2","attributes":{"target":2,"fulfilled":true,"friendly_name":"Workouts this week"}})");
}

TEST_CASE("ha_stats: the last session body matches the plan's fixture") {
  auto state = make_seed_state();
  const auto routine = add_routine_b(state);
  const auto session = add_session(state, make_december_ms(24, 9, 41), routine, 0);
  add_set(state, session, state.exercises.front().id, make_december_ms(24, 9, 45));
  CHECK(history::encode_last_session_state(state, kLastName) ==
        R"({"state":"2026-12-24T09:41:00+01:00","attributes":{"device_class":"timestamp","routine":"Routine B",)"
        R"("variant":"B1","friendly_name":"Last workout"}})");
}

TEST_CASE("ha_stats: a free session has no routine or variant; nothing logged has no body") {
  auto state = make_seed_state();
  CHECK_FALSE(history::encode_last_session_state(state, kLastName).has_value());
  const auto session = add_session(state, make_december_ms(22, 18));
  CHECK_FALSE(history::encode_last_session_state(state, kLastName).has_value());  // no set yet
  add_set(state, session, state.exercises.front().id, make_december_ms(22, 18, 5));
  CHECK(history::encode_last_session_state(state, kLastName) ==
        R"({"state":"2026-12-22T18:00:00+01:00","attributes":{"device_class":"timestamp","routine":null,)"
        R"("variant":null,"friendly_name":"Last workout"}})");
}

TEST_CASE("ha_stats: the last session is the newest counted set's; a hidden set does not count") {
  auto state = make_seed_state();
  const auto exercise = state.exercises.front().id;
  add_set(state, add_session(state, make_december_ms(21, 8)), exercise, make_december_ms(21, 8));
  const auto later = add_session(state, make_december_ms(23, 8));
  add_set(state, later, exercise, make_december_ms(23, 8)).is_hidden = true;
  const auto body = history::encode_last_session_state(state, kLastName);
  REQUIRE(body.has_value());
  CHECK(body->starts_with(R"({"state":"2026-12-21T08:00:00+01:00")"));
}

TEST_CASE("ha_stats: times carry the local offset, summer time too") {
  CHECK(history::format_local_iso_time(make_december_ms(24, 9, 41)) == "2026-12-24T09:41:00+01:00");
  CHECK(history::format_local_iso_time(make_ms({2026, 7, 1}, 6, 5) + 7000) == "2026-07-01T06:05:07+02:00");
}

TEST_CASE("ha_stats: make_ha_stats counts this week's training days against the target") {
  auto state = make_seed_state();
  const auto exercise = state.exercises.front().id;
  add_set(state, add_session(state, make_december_ms(20)), exercise, make_december_ms(20));  // Sunday: last week
  add_set(state, add_session(state, make_december_ms(22)), exercise, make_december_ms(22));
  const history::HaStats stats =
      history::make_ha_stats(state, {make_december_ms(24, 10), false}, kLastName, kWeekName);
  CHECK(stats.week == history::encode_week_state(1, 2, kWeekName));
  CHECK(stats.last_session == history::encode_last_session_state(state, kLastName));
  // The clock not set: no week to count.
  CHECK_FALSE(history::make_ha_stats(state, {make_december_ms(24, 10), true}, kLastName, kWeekName).week);
}
