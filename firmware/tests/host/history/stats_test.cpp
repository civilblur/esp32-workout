#include "history/model/stats.h"

#include <doctest/doctest.h>

#include <vector>

#include "history/model/training_days.h"
#include "history_test_support.h"

using namespace test_support;
using exercises::MuscleGroup;
using history::StatsRange;

namespace {

int32_t day_of(int32_t year, int32_t month, int32_t day) { return calendar::to_day_number({year, month, day}); }

// A session of one set at the time; returns the session.
journal::RecordId add_one(history::TrainingState& state, const journal::RecordId& exercise_id, int64_t at_ms,
                          int32_t weight_g, int32_t reps = 10) {
  const auto session_id = add_session(state, at_ms);
  auto& set = add_set(state, session_id, exercise_id, at_ms);
  set.weight_g = weight_g;
  set.reps = reps;
  return session_id;
}

history::ExerciseStats get_stats(const history::TrainingState& state, const journal::RecordId& id,
                                 StatsRange range = StatsRange::weeks_12) {
  return history::get_exercise_stats(state, id, range, kToday);
}

history::GroupStats get_group(const history::TrainingState& state, MuscleGroup group,
                              StatsRange range = StatsRange::weeks_4) {
  const auto rows = history::get_muscle_stats(state, range, kToday);
  REQUIRE(rows.size() == exercises::kMuscleGroupCount);
  return rows[static_cast<size_t>(group)];
}

}  // namespace

TEST_CASE("stats.set_without_exercise_never_counts") {
  auto state = make_seed_state();
  const auto unknown = make_id(9999);
  add_one(state, unknown, make_december_ms(15), 50000);
  CHECK(get_stats(state, unknown).points.empty());
  for (const auto& row : history::get_muscle_stats(state, StatsRange::weeks_4, kToday)) {
    CHECK(row.last_main == 0);
    CHECK(row.last_helping == 0);
    CHECK(row.average_main_x10 == 0);
  }
  CHECK(history::get_training_days(state).empty());
  CHECK(history::get_stats_exercises(state, nullptr, -1).empty());
}

TEST_CASE("stats.hidden_exercise_still_counts") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  state.exercises.back().is_hidden = true;
  add_one(state, exercise, make_december_ms(15), 50000);
  CHECK(get_stats(state, exercise).points.size() == 1);
  CHECK(get_group(state, MuscleGroup::back).last_main == 1);
  CHECK(history::get_training_days(state).size() == 1);
  CHECK(history::get_stats_exercises(state, nullptr, -1) == std::vector{exercise});
}

TEST_CASE("stats.hidden_set_never_counts") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_december_ms(15), 50000);
  state.sets.back().is_hidden = true;
  CHECK(get_stats(state, exercise).session_count == 0);
  CHECK(get_group(state, MuscleGroup::back).last_main == 0);
  CHECK(history::get_stats_exercises(state, nullptr, -1).empty());
}

TEST_CASE("stats.hidden_session_counts_again_after_a_later_set") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  const auto session_id = add_one(state, exercise, make_december_ms(15), 50000);
  state.sessions.back().is_hidden = true;
  state.sessions.back().changed_at_ms = make_december_ms(15, 13);
  CHECK(get_stats(state, exercise).points.empty());
  CHECK(get_group(state, MuscleGroup::back).last_main == 0);

  add_set(state, session_id, exercise, make_december_ms(15, 14)).weight_g = 40000;
  CHECK(get_stats(state, exercise).points.size() == 1);
  CHECK(get_group(state, MuscleGroup::back).last_main == 2);
}

TEST_CASE("stats.top_set_per_session") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  const auto session_id = add_one(state, exercise, make_december_ms(15), 55000, 10);
  auto& heavier = add_set(state, session_id, exercise, make_december_ms(15, 13));
  heavier.weight_g = 57500;
  heavier.reps = 6;
  auto stats = get_stats(state, exercise);
  REQUIRE(stats.points.size() == 1);
  CHECK(stats.session_count == 1);
  CHECK(stats.points[0].day == day_of(2026, 12, 15));
  CHECK(stats.points[0].weight_g == 57500);
  CHECK(stats.points[0].reps == 6);

  auto& more = add_set(state, session_id, exercise, make_december_ms(15, 14));  // a tie: more reps
  more.weight_g = 57500;
  more.reps = 8;
  stats = get_stats(state, exercise);
  CHECK(stats.points[0].reps == 8);
  REQUIRE(stats.top.has_value());
  CHECK(stats.top->reps == 8);
}

TEST_CASE("stats.top_is_the_heaviest_then_more_reps_then_later") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_december_ms(1), 60000, 8);
  add_one(state, exercise, make_december_ms(8), 60000, 8);
  add_one(state, exercise, make_december_ms(15), 50000, 20);
  const auto stats = get_stats(state, exercise);
  REQUIRE(stats.top.has_value());
  CHECK(stats.top->day == day_of(2026, 12, 8));
  CHECK(stats.change_g == -10000);
}

TEST_CASE("stats.sessions_of_a_day_in_logging_order") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_december_ms(15, 18), 60000);  // stored first, logged second
  add_one(state, exercise, make_december_ms(15, 8), 50000);
  const auto stats = get_stats(state, exercise);
  REQUIRE(stats.points.size() == 2);
  CHECK(stats.points[0].weight_g == 50000);
  CHECK(stats.points[1].is_best);
}

TEST_CASE("stats.bests_over_all_history") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_ms({2026, 6, 1}), 50000);   // the first ever: no best
  add_one(state, exercise, make_ms({2026, 6, 8}), 60000);   // before the range
  add_one(state, exercise, make_december_ms(1), 60000);     // equal: no best
  add_one(state, exercise, make_december_ms(8), 62500);
  const auto stats = get_stats(state, exercise);
  REQUIRE(stats.points.size() == 2);
  CHECK_FALSE(stats.points[0].is_best);
  CHECK(stats.points[1].is_best);
  const auto all = get_stats(state, exercise, StatsRange::all);
  REQUIRE(all.points.size() == 4);
  CHECK_FALSE(all.points[0].is_best);
  CHECK(all.points[1].is_best);
}

TEST_CASE("stats.change_needs_two_points") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_december_ms(1), 50000);
  CHECK_FALSE(get_stats(state, exercise).change_g.has_value());
  add_one(state, exercise, make_december_ms(8), 57500);
  CHECK(get_stats(state, exercise).change_g == 7500);
}

TEST_CASE("stats.range_cuts_by_week") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_ms({2026, 11, 29}), 50000);
  add_one(state, exercise, make_ms({2026, 11, 30}), 55000);
  const auto stats = get_stats(state, exercise, StatsRange::weeks_4);
  REQUIRE(stats.points.size() == 1);
  CHECK(stats.points[0].day == day_of(2026, 11, 30));
}

TEST_CASE("stats.points_by_date_keep_gaps") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_ms({2026, 10, 7}), 50000);
  add_one(state, exercise, make_ms({2026, 10, 14}), 50000);
  add_one(state, exercise, make_ms({2026, 12, 2}), 50000);
  const auto stats = get_stats(state, exercise);
  const int32_t first = history::get_range_days(StatsRange::weeks_12, kToday, history::kNoTrainingDay).first_day;
  REQUIRE(stats.points.size() == 3);
  CHECK(stats.points[0].day - first == 2);
  CHECK(stats.points[1].day - first == 9);
  CHECK(stats.points[2].day - first == 58);
}

TEST_CASE("stats.range_is_whole_weeks") {
  const int32_t sunday = day_of(2026, 12, 27);
  const auto check = [&](StatsRange range, int32_t first_training_day, int32_t first) {
    const auto days = history::get_range_days(range, kToday, first_training_day);
    CHECK(days.first_day == first);
    CHECK(days.last_day == sunday);
  };
  const int32_t monday = day_of(2026, 12, 21);
  check(StatsRange::weeks_4, history::kNoTrainingDay, day_of(2026, 11, 30));
  check(StatsRange::weeks_12, history::kNoTrainingDay, day_of(2026, 10, 5));
  check(StatsRange::year_1, history::kNoTrainingDay, monday - 51 * 7);
  check(StatsRange::all, day_of(2026, 9, 2), day_of(2026, 8, 31));
  check(StatsRange::all, history::kNoTrainingDay, monday);
  check(StatsRange::all, day_of(1990, 1, 1), monday - 519 * 7);  // at most 520 weeks
}

TEST_CASE("stats.empty_range") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_ms({2026, 6, 1}), 50000);
  const auto stats = get_stats(state, exercise, StatsRange::weeks_4);
  CHECK(stats.session_count == 0);
  CHECK(stats.points.empty());
  CHECK_FALSE(stats.top.has_value());
  CHECK_FALSE(stats.change_g.has_value());
}

TEST_CASE("stats.all_with_150_sessions") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  const int32_t start = day_of(2026, 1, 1);
  for (int32_t i = 0; i < 150; ++i) {
    // Every other day, one step heavier each tenth session.
    add_one(state, exercise, make_ms(calendar::from_day_number(start + i * 2)), 50000 + i / 10 * 2500);
  }
  const auto stats = get_stats(state, exercise, StatsRange::all);
  CHECK(stats.session_count == 150);
  REQUIRE(stats.points.size() == 10);  // January to October
  CHECK(stats.points.front().day == day_of(2026, 1, 1));
  CHECK(stats.points.back().day == day_of(2026, 10, 1));
  for (size_t i = 0; i < stats.points.size(); ++i) {
    if (i > 0) CHECK(stats.points[i].day > stats.points[i - 1].day);
    CHECK(stats.points[i].is_best);  // every month holds a new best
  }
  CHECK(stats.points.front().weight_g == 52500);  // January's 16 sessions: the month's top set
  REQUIRE(stats.top.has_value());
  CHECK(stats.top->weight_g == 85000);
  CHECK(stats.change_g == 32500);
}

TEST_CASE("stats.all_reaches_121_monthly_points") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_ten_years_of_mondays(state, exercise);
  const auto stats = history::get_exercise_stats(state, exercise, StatsRange::all, {2027, 1, 17});
  REQUIRE(stats.points.size() == 121);
  CHECK(stats.points.front().day == day_of(2017, 1, 1));
  CHECK(stats.points.back().day == day_of(2027, 1, 1));
}

TEST_CASE("stats.up_to_100_sessions_are_points") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  const int32_t start = day_of(2026, 1, 1);
  for (int32_t i = 0; i < 100; ++i) add_one(state, exercise, make_ms(calendar::from_day_number(start + i)), 50000);
  CHECK(get_stats(state, exercise, StatsRange::all).points.size() == 100);
  add_one(state, exercise, make_ms(calendar::from_day_number(start + 100)), 50000);
  CHECK(get_stats(state, exercise, StatsRange::all).points.size() == 4);
}

TEST_CASE("stats.muscle_last_week_and_average") {
  auto state = make_seed_state();
  const auto row = add_exercise(state, MuscleGroup::back);
  const auto curl = add_exercise(state, MuscleGroup::biceps);
  state.exercises.back().secondary = {MuscleGroup::back, MuscleGroup::back, MuscleGroup::biceps};
  const auto add_sets = [&](const journal::RecordId& exercise, int64_t at, int count) {
    const auto session_id = add_session(state, at);
    for (int i = 0; i < count; ++i) add_set(state, session_id, exercise, at);
  };
  add_sets(row, make_december_ms(14), 6);  // last week: Monday 14 to Sunday 20
  add_sets(curl, make_december_ms(20), 3);
  add_sets(row, make_ms({2026, 11, 23}), 4);  // the fourth week back
  add_sets(row, make_ms({2026, 11, 22}), 9);  // before the four weeks
  add_sets(row, make_december_ms(21), 5);     // this week, not over

  const auto back = get_group(state, MuscleGroup::back);
  CHECK(back.group == MuscleGroup::back);
  CHECK(back.last_main == 6);
  CHECK(back.last_helping == 3);
  CHECK(back.average_main_x10 == 25);
  const auto biceps = get_group(state, MuscleGroup::biceps);
  CHECK(biceps.last_main == 3);
  CHECK(biceps.last_helping == 0);
  CHECK(biceps.average_main_x10 == 8);  // 3 in 4 weeks, rounded
  CHECK(get_group(state, MuscleGroup::back, StatsRange::weeks_12).average_main_x10 == 16);  // 19 / 12
  CHECK(get_group(state, MuscleGroup::back, StatsRange::year_1).average_main_x10 == 4);     // 19 / 52
  CHECK(get_group(state, MuscleGroup::back, StatsRange::all).average_main_x10 == 38);       // 19 / 5 weeks, from 22 November
}

TEST_CASE("stats.all_average_without_a_complete_week") {
  auto state = make_seed_state();
  const auto exercise = add_exercise(state, MuscleGroup::back);
  add_one(state, exercise, make_december_ms(22), 50000);
  CHECK(get_group(state, MuscleGroup::back, StatsRange::all).average_main_x10 == 0);
}

TEST_CASE("stats.exercises_next_routine_first_then_by_name") {
  auto state = make_seed_state();
  const auto routine_id = add_routine(state, {MuscleGroup::back, MuscleGroup::chest, MuscleGroup::quads});
  const auto& entries = state.find_routine(routine_id)->entries;
  const auto first = entries[0].exercise_id;
  const auto second = entries[1].exercise_id;  // the third has no set
  const auto set_name = [&](const journal::RecordId& id, const char* name) {
    for (auto& exercise : state.exercises) {
      if (exercise.id == id) exercise.name = name;
    }
  };
  const auto zercher = add_exercise(state, MuscleGroup::quads);
  const auto arnold = add_exercise(state, MuscleGroup::shoulders);
  set_name(first, "Row");
  set_name(second, "Bench");
  set_name(zercher, "Zercher");
  set_name(arnold, "Arnold");
  for (const auto& id : {zercher, second, arnold, first}) add_one(state, id, make_december_ms(15), 50000);

  CHECK(history::get_stats_exercises(state, state.find_routine(routine_id), -1) ==
        std::vector{first, second, arnold, zercher});
  CHECK(history::get_stats_exercises(state, nullptr, -1) == std::vector{arnold, second, first, zercher});
}
