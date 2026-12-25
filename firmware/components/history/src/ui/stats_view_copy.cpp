// make_stats_view: see history/ui/stats_view.h. No LVGL: the host tests build it.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
#include <tuple>

#include "copy/copy.h"
#include "exercises/model/muscle_colours.h"
#include "exercises/model/weight_text.h"
#include "history/model/training_days.h"
#include "history/ui/stats_view.h"
#include "ui_kit/palette.h"

namespace history::ui {
namespace {

using copy::CopyId;
using exercises::MuscleGroup;

constexpr size_t kMaxLabelledPoints = 16;
constexpr int32_t kMinScaleSets = 12;  // the muscle bars' track holds at least this many sets
constexpr double kHelpingMix = 0.5;    // the group's colour at 50 % (DESIGN-LANGUAGE)

constexpr std::array<CopyId, 12> kMonths{CopyId::month_1, CopyId::month_2,  CopyId::month_3,  CopyId::month_4,
                                         CopyId::month_5, CopyId::month_6,  CopyId::month_7,  CopyId::month_8,
                                         CopyId::month_9, CopyId::month_10, CopyId::month_11, CopyId::month_12};
// In MuscleGroup's order.
constexpr std::array<CopyId, exercises::kMuscleGroupCount> kGroups{
    CopyId::group_chest,    CopyId::group_back,  CopyId::group_shoulders,  CopyId::group_biceps,
    CopyId::group_triceps,  CopyId::group_forearms, CopyId::group_core,    CopyId::group_quads,
    CopyId::group_hamstrings, CopyId::group_glutes, CopyId::group_calves,  CopyId::group_traps};

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string_view> values) {
  return copy::format_copy(id, copy::Language::en, std::vector<std::string_view>(values));
}

std::string to_kg(int32_t grams) { return format_word(CopyId::kg_value, {exercises::to_kg_text(grams)}); }

// Tenths, without ".0": 55 → "5.5", 30 → "3".
std::string to_tenths_text(int32_t tenths) {
  std::string words = std::to_string(tenths / 10);
  if (tenths % 10 != 0) words += "." + std::to_string(tenths % 10);
  return words;
}

StatsFigure make_change(const std::optional<int32_t>& change_g) {
  StatsFigure figure{.label = get_word(CopyId::change), .value = get_word(CopyId::no_value)};
  if (!change_g) return figure;
  const std::string words = to_kg(std::abs(*change_g));
  figure.is_gain = *change_g > 0;
  figure.value = *change_g > 0   ? format_word(CopyId::change_gain, {words})
                 : *change_g < 0 ? format_word(CopyId::change_loss, {words})
                                 : words;
  return figure;
}

// Three grid lines a whole, round number of kilograms apart that hold every point.
void set_y_axis(ui_kit::PointChartSpec& chart, int32_t min_g, int32_t max_g) {
  constexpr std::array<int32_t, 11> kStepsKg{1, 2, 5, 10, 20, 25, 50, 100, 200, 500, 1000};
  int32_t step = 0;
  int32_t low = 0;
  for (const int32_t step_kg : kStepsKg) {
    step = step_kg * 1000;
    low = min_g / step * step;
    if (low + 2 * step >= max_g) break;
  }
  // Room under a lone weight: it then stands on the middle line.
  if (min_g == max_g && low == min_g && low >= step) low -= step;
  chart.y_min = low;
  chart.y_max = low + 2 * step;
  for (int32_t line = 0; line < 3; ++line) {
    const int32_t value = low + line * step;
    chart.y_labels.push_back({value, exercises::to_kg_text(value)});
  }
}

// The months beginning inside the chart.
void set_x_axis(ui_kit::PointChartSpec& chart) {
  calendar::Date month = calendar::from_day_number(chart.first_day);
  if (month.day != 1) {
    month.day = 1;
    month = calendar::from_day_number(calendar::to_day_number(month) + 31);
    month.day = 1;
  }
  for (int32_t day = calendar::to_day_number(month); day <= chart.last_day;) {
    const calendar::Date date = calendar::from_day_number(day);
    chart.x_labels.push_back({day, get_word(kMonths[static_cast<size_t>(date.month - 1)])});
    calendar::Date next = calendar::from_day_number(day + 31);
    next.day = 1;
    day = calendar::to_day_number(next);
  }
}

ui_kit::PointChartSpec make_chart(const ExerciseStats& stats, const RangeDays& days) {
  ui_kit::PointChartSpec chart;
  // A month's point stands on its first day, which may be before the range's.
  chart.first_day = std::min(days.first_day, stats.points.front().day);
  chart.last_day = days.last_day;
  // Reps belong to one session: not to a month's point.
  chart.shows_point_labels = stats.points.size() <= kMaxLabelledPoints &&
                             stats.points.size() == static_cast<size_t>(stats.session_count);
  int32_t min_g = stats.points.front().weight_g;
  int32_t max_g = min_g;
  for (const TopSetPoint& point : stats.points) {
    min_g = std::min(min_g, point.weight_g);
    max_g = std::max(max_g, point.weight_g);
    chart.points.push_back({.x_day = point.day,
                            .y = point.weight_g,
                            .label = chart.shows_point_labels ? std::to_string(point.reps) : std::string(),
                            .is_marked = point.is_best});
  }
  set_y_axis(chart, min_g, max_g);
  set_x_axis(chart);
  return chart;
}

void fill_exercise(StatsView& view, const TrainingState& state, const StatsChoice& choice,
                   const calendar::Date& today) {
  const exercises::Exercise* exercise = state.find_exercise(*choice.exercise_id);
  if (exercise == nullptr) return;
  view.exercise_name = exercise->name;
  const ExerciseStats stats = get_exercise_stats(state, exercise->id, choice.range, today);
  if (stats.points.empty()) {
    view.no_sets = get_word(CopyId::no_sets_in_range);
    return;
  }
  view.figures = {
      {.label = get_word(CopyId::sessions), .value = std::to_string(stats.session_count)},
      {.label = get_word(CopyId::top_set),
       .value = format_word(CopyId::sets_reps, {to_kg(stats.top->weight_g), std::to_string(stats.top->reps)})},
      make_change(stats.change_g)};
  const std::vector<int32_t> trained = get_training_days(state);
  view.chart = make_chart(
      stats, get_range_days(choice.range, today, trained.empty() ? kNoTrainingDay : trained.front()));
  if (view.chart->shows_point_labels) view.reps_legend = get_word(CopyId::reps_above);
  view.best_legend = get_word(CopyId::new_best);
}

void fill_muscles(StatsView& view, const TrainingState& state, StatsRange range, const calendar::Date& today,
                  bool is_light) {
  view.sets_header = get_word(CopyId::sets_header);
  view.main_legend = get_word(CopyId::main);
  view.helping_legend = get_word(CopyId::helping);
  view.last_header = get_word(CopyId::last);
  view.average_header = get_word(CopyId::avg);
  const std::vector<GroupStats> groups = get_muscle_stats(state, range, today);
  int32_t scale_x10 = kMinScaleSets * 10;
  for (const GroupStats& group : groups) {
    scale_x10 = std::max({scale_x10, (group.last_main + group.last_helping) * 10, group.average_main_x10});
  }
  const uint32_t background = (is_light ? ui_kit::kLightRgb : ui_kit::kDarkRgb).background;
  const auto to_permille = [scale_x10](int32_t sets_x10) { return (sets_x10 * 1000 + scale_x10 / 2) / scale_x10; };
  for (const GroupStats& group : groups) {
    const uint32_t rgb = exercises::get_group_rgb(group.group, is_light);
    view.muscles.push_back({.name = get_word(kGroups[static_cast<size_t>(group.group)]),
                            .is_idle = group.last_main == 0,
                            .bar = {.main_permille = to_permille(group.last_main * 10),
                                    .helping_permille = to_permille(group.last_helping * 10),
                                    .average_permille = to_permille(group.average_main_x10),
                                    .main_rgb = rgb,
                                    .helping_rgb = exercises::mix_rgb(rgb, background, kHelpingMix)},
                            .last = std::to_string(group.last_main),
                            .average = to_tenths_text(group.average_main_x10)});
  }
}

}  // namespace

bool has_same_content(const StatsView& a, const StatsView& b) {
  const auto get_content = [](const StatsView& view) {
    return std::tie(view.modes, view.ranges, view.mode, view.range, view.message, view.exercise_name, view.figures,
                    view.no_sets, view.chart, view.reps_legend, view.best_legend, view.sets_header, view.main_legend,
                    view.helping_legend, view.last_header, view.average_header, view.muscles);
  };
  return get_content(a) == get_content(b);
}

StatsView make_stats_view(const TrainingState& state, const StatsChoice& choice, const calendar::Date& today,
                          bool is_light) {
  StatsView view;
  view.modes = {get_word(CopyId::stats_exercise), get_word(CopyId::stats_muscles)};
  view.ranges = {get_word(CopyId::range_4w), get_word(CopyId::range_12w), get_word(CopyId::range_1y),
                 get_word(CopyId::range_all)};
  view.mode = static_cast<int32_t>(choice.mode);
  view.range = static_cast<int32_t>(choice.range);
  if (!choice.exercise_id) {  // no exercise has a counted set
    view.message = get_word(CopyId::stats_empty);
  } else if (choice.mode == StatsMode::muscles) {
    fill_muscles(view, state, choice.range, today, is_light);
  } else {
    fill_exercise(view, state, choice, today);
  }
  return view;
}

}  // namespace history::ui
