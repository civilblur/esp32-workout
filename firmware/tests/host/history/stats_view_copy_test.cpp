#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "history/ui/stats_view.h"
#include "history_test_support.h"
#include "ui_kit/palette.h"

using namespace test_support;
using exercises::MuscleGroup;
using history::StatsRange;
using history::ui::StatsChoice;
using history::ui::StatsMode;
using history::ui::StatsView;
using history::ui::make_stats_view;

namespace {

// A Sunday: 12 weeks then start on Monday 28 September, so October, November and December begin inside.
constexpr calendar::Date kSunday{2026, 12, 20};

void add_one(history::TrainingState& state, const journal::RecordId& exercise_id, int64_t at_ms, int32_t weight_g,
             int32_t reps) {
  const auto session_id = add_session(state, at_ms);
  auto& set = add_set(state, session_id, exercise_id, at_ms);
  set.weight_g = weight_g;
  set.reps = reps;
}

// Stats.dc.html's deadlifts: one top set a week, days from 28 September.
struct Deadlifts {
  history::TrainingState state = make_seed_state();
  journal::RecordId id = add_exercise(state, MuscleGroup::back);

  Deadlifts() {
    state.exercises.back().name = "Deadlifts";
    const struct {
      int32_t day, weight_g, reps;
    } sets[] = {{2, 52500, 8},  {9, 52500, 10},  {16, 55000, 8}, {23, 55000, 8}, {30, 55000, 10}, {37, 57500, 6},
                {44, 57500, 8}, {58, 57500, 8},  {65, 57500, 10}, {72, 60000, 6}, {79, 60000, 8}};
    const int32_t monday = calendar::to_day_number({2026, 9, 28});
    for (const auto& set : sets) {
      add_one(state, id, make_ms(calendar::from_day_number(monday + set.day)), set.weight_g, set.reps);
    }
  }
  StatsView view(StatsRange range = StatsRange::weeks_12) const {
    return make_stats_view(state, {.range = range, .exercise_id = id}, kSunday, false);
  }
};

std::vector<std::string> texts(const std::vector<ui_kit::ChartAxisLabel>& labels) {
  std::vector<std::string> words;
  for (const auto& label : labels) words.push_back(label.text);
  return words;
}

// count sessions of one exercise, one a day up to 20 December.
StatsView view_of_sessions(int count, StatsRange range) {
  history::TrainingState state = make_seed_state();
  const auto id = add_exercise(state, MuscleGroup::back);
  const int32_t last = calendar::to_day_number(kSunday);
  for (int index = 0; index < count; ++index) {
    add_one(state, id, make_ms(calendar::from_day_number(last - (count - 1 - index))), 20000, 10);
  }
  return make_stats_view(state, {.range = range, .exercise_id = id}, kSunday, false);
}

}  // namespace

TEST_CASE("stats_view: the switches") {
  const StatsView view = Deadlifts().view(StatsRange::year_1);
  CHECK(view.modes == std::vector<std::string>{"Exercise", "Muscles"});
  CHECK(view.ranges == std::vector<std::string>{"4W", "12W", "1Y", "All"});
  CHECK(view.mode == 0);
  CHECK(view.range == 2);
}

TEST_CASE("stats_view: deadlifts over 12 weeks") {
  const StatsView view = Deadlifts().view();
  CHECK(view.message.empty());
  CHECK(view.no_sets.empty());
  CHECK(view.exercise_name == "Deadlifts");
  REQUIRE(view.figures.size() == 3);
  CHECK(view.figures[0].label == "Sessions");
  CHECK(view.figures[0].value == "11");
  CHECK(view.figures[1].label == "Top set");
  CHECK(view.figures[1].value == "60 kg × 8");
  CHECK(view.figures[2].label == "Change");
  CHECK(view.figures[2].value == "+7.5 kg");
  CHECK(view.figures[2].is_gain);

  REQUIRE(view.chart);
  const ui_kit::PointChartSpec& chart = *view.chart;
  CHECK(chart.first_day == calendar::to_day_number({2026, 9, 28}));
  CHECK(chart.last_day == calendar::to_day_number(kSunday));
  CHECK(texts(chart.y_labels) == std::vector<std::string>{"50", "55", "60"});
  CHECK(chart.y_min == 50000);
  CHECK(chart.y_max == 60000);
  CHECK(texts(chart.x_labels) == std::vector<std::string>{"Oct", "Nov", "Dec"});
  CHECK(chart.x_labels[0].value == calendar::to_day_number({2026, 10, 1}));
  REQUIRE(chart.points.size() == 11);
  CHECK(chart.shows_point_labels);
  CHECK(chart.points[0].label == "8");
  CHECK(chart.points[0].y == 52500);
  CHECK_FALSE(chart.points[0].is_marked);
  CHECK(chart.points[2].is_marked);  // 55 kg, a new best
  CHECK_FALSE(chart.points[3].is_marked);
  CHECK(view.reps_legend == "Reps above each set");
  CHECK(view.best_legend == "New best");
}

TEST_CASE("stats_view: reps labels only up to 16 points") {
  CHECK(view_of_sessions(16, StatsRange::weeks_12).chart->shows_point_labels);
  const StatsView view = view_of_sessions(17, StatsRange::weeks_12);
  CHECK_FALSE(view.chart->shows_point_labels);
  CHECK(view.reps_legend.empty());
  CHECK(view.best_legend == "New best");
}

TEST_CASE("stats_view: monthly points have no reps labels and stay inside the chart") {
  const StatsView view = view_of_sessions(101, StatsRange::all);
  REQUIRE(view.chart);
  CHECK(view.figures[0].value == "101");
  CHECK(view.chart->points.size() <= 5);
  CHECK_FALSE(view.chart->shows_point_labels);
  CHECK(view.reps_legend.empty());
  // A month's point stands on its first day, before the first week of training.
  CHECK(view.chart->first_day <= view.chart->points.front().x_day);
}

TEST_CASE("stats_view: chart_takes_121_points") {
  history::TrainingState state = make_seed_state();
  const auto id = add_exercise(state, MuscleGroup::back);
  add_ten_years_of_mondays(state, id);
  const StatsView view = make_stats_view(state, {.range = StatsRange::all, .exercise_id = id}, {2027, 1, 17}, false);
  REQUIRE(view.chart);
  const ui_kit::PointChartSpec& chart = *view.chart;
  REQUIRE(chart.points.size() == 121);
  CHECK(std::ranges::all_of(chart.points, [&](const auto& point) {
    return point.x_day >= chart.first_day && point.x_day <= chart.last_day;
  }));
  CHECK_FALSE(chart.shows_point_labels);
}

TEST_CASE("stats_view: one point has no change") {
  const StatsView view = view_of_sessions(1, StatsRange::weeks_12);
  CHECK(view.figures[2].value == "–");
  CHECK_FALSE(view.figures[2].is_gain);
  REQUIRE(view.chart);
  // Three lines with the one weight in the middle.
  CHECK(texts(view.chart->y_labels) == std::vector<std::string>{"19", "20", "21"});
}

TEST_CASE("stats_view: a lighter last session is a loss, not in the accent") {
  history::TrainingState state = make_seed_state();
  const auto id = add_exercise(state, MuscleGroup::back);
  add_one(state, id, make_ms({2026, 12, 7}), 60000, 8);
  add_one(state, id, make_ms({2026, 12, 14}), 57500, 8);
  const StatsView view = make_stats_view(state, {.exercise_id = id}, kSunday, false);
  CHECK(view.figures[2].value == "−2.5 kg");
  CHECK_FALSE(view.figures[2].is_gain);
}

TEST_CASE("stats_view: no sets of the exercise in the range") {
  auto deadlifts = Deadlifts();
  const StatsView view = make_stats_view(deadlifts.state, {.range = StatsRange::weeks_4, .exercise_id = deadlifts.id},
                                         {2027, 3, 1}, false);
  CHECK(view.no_sets == "No sets of this exercise in this range");
  CHECK(view.exercise_name == "Deadlifts");
  CHECK(view.figures.empty());
  CHECK_FALSE(view.chart);
  CHECK(view.reps_legend.empty());
}

TEST_CASE("stats_view: nothing logged") {
  const auto state = make_seed_state();
  for (const StatsMode mode : {StatsMode::exercise, StatsMode::muscles}) {
    const StatsView view = make_stats_view(state, {.mode = mode}, kToday, false);
    CHECK(view.message == "Log a session to see stats here");
    CHECK(view.exercise_name.empty());
    CHECK(view.muscles.empty());
    CHECK_FALSE(view.chart);
  }
}

TEST_CASE("stats_view: the muscle rows") {
  history::TrainingState state = make_seed_state();
  const auto core = add_exercise(state, MuscleGroup::core);
  state.exercises.back().secondary = {MuscleGroup::glutes};
  const auto chest = add_exercise(state, MuscleGroup::chest);
  // Four complete weeks before 14 December's: 22 core sets (6 in the last one), 12 chest sets (none in the last).
  const int32_t this_week = calendar::to_day_number({2026, 12, 14});
  const auto add = [&](const journal::RecordId& exercise_id, int32_t weeks_back, int count) {
    const auto at = make_ms(calendar::from_day_number(this_week - 7 * weeks_back));
    const auto session_id = add_session(state, at);
    for (int number = 0; number < count; ++number) add_set(state, session_id, exercise_id, at + number);
  };
  add(core, 1, 6);
  add(core, 2, 16);
  add(chest, 3, 12);

  const StatsView view =
      make_stats_view(state, {.mode = StatsMode::muscles, .range = StatsRange::weeks_4, .exercise_id = core}, kSunday,
                      false);
  CHECK(view.sets_header == "Sets");
  CHECK(view.main_legend == "Main");
  CHECK(view.helping_legend == "Helping");
  CHECK(view.last_header == "Last");
  CHECK(view.average_header == "Avg");
  CHECK_FALSE(view.chart);
  REQUIRE(view.muscles.size() == 12);

  const auto& abs = view.muscles[static_cast<size_t>(MuscleGroup::core)];
  CHECK(abs.name == "Abs / core");
  CHECK(abs.last == "6");
  CHECK(abs.average == "5.5");
  CHECK_FALSE(abs.is_idle);
  CHECK(abs.bar.main_permille == 500);  // on a scale of 12
  CHECK(abs.bar.average_permille == 458);
  CHECK(abs.bar.helping_permille == 0);

  const auto& chest_row = view.muscles[static_cast<size_t>(MuscleGroup::chest)];
  CHECK(chest_row.average == "3");
  CHECK(chest_row.last == "0");
  CHECK(chest_row.is_idle);

  const auto& glutes = view.muscles[static_cast<size_t>(MuscleGroup::glutes)];
  CHECK(glutes.bar.helping_permille == 500);
  CHECK(glutes.average == "0");
  CHECK(abs.bar.main_rgb == 0xA58CFF);
  CHECK(abs.bar.helping_rgb != abs.bar.main_rgb);
}

TEST_CASE("stats_view: the bar's scale grows with the largest value") {
  history::TrainingState state = make_seed_state();
  const auto id = add_exercise(state, MuscleGroup::back);
  const auto at = make_ms({2026, 12, 8});
  const auto session_id = add_session(state, at);
  for (int number = 0; number < 24; ++number) add_set(state, session_id, id, at + number);
  const StatsView view = make_stats_view(state, {.mode = StatsMode::muscles, .exercise_id = id}, kSunday, true);
  const auto& back = view.muscles[static_cast<size_t>(MuscleGroup::back)];
  CHECK(back.bar.main_permille == 1000);
  CHECK(back.bar.average_permille == 83);  // 24 sets over 12 weeks: 2 of 24
}

TEST_CASE("stats_view: same content") {
  const StatsView view = view_of_sessions(3, StatsRange::weeks_12);
  StatsView other = view_of_sessions(3, StatsRange::weeks_12);
  other.on_picker = [] {};  // callbacks are not content
  CHECK(history::ui::has_same_content(view, other));
  CHECK_FALSE(history::ui::has_same_content(view, view_of_sessions(4, StatsRange::weeks_12)));
  CHECK_FALSE(history::ui::has_same_content(view, view_of_sessions(3, StatsRange::year_1)));
  REQUIRE(other.chart);
  other.chart->points.back().y += 1;
  CHECK_FALSE(history::ui::has_same_content(view, other));
}
