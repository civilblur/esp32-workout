#pragma once
// What the STATS tab shows (Stats.dc.html), as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "calendar/date.h"
#include "history/model/stats.h"
#include "history/model/training_state.h"
#include "journal/model/record.h"
#include "ui_kit/widget_specs.h"

namespace history::ui {

enum class StatsMode { exercise, muscles };  // the switch's order

// What is picked on the tab. exercise_id: the one the exercise view shows; none when nothing is logged.
struct StatsChoice {
  StatsMode mode = StatsMode::exercise;
  StatsRange range = StatsRange::weeks_12;  // the switch's order
  std::optional<journal::RecordId> exercise_id;
};

struct StatsFigure {
  std::string label;
  std::string value;
  bool is_gain = false;  // in the accent

  bool operator==(const StatsFigure&) const = default;
};

struct MuscleRow {
  std::string name;
  bool is_idle = false;  // no main set last week: the name dim
  ui_kit::GroupBarSpec bar;
  std::string last;
  std::string average;

  bool operator==(const MuscleRow&) const = default;
};

struct StatsView {
  std::vector<std::string> modes;   // EXERCISE, MUSCLES
  std::vector<std::string> ranges;  // 4W, 12W, 1Y, ALL
  int32_t mode = 0;
  int32_t range = 0;
  std::string message;  // instead of a view (nothing logged); empty: none

  // The exercise view.
  std::string exercise_name;  // the user's own text; empty: no picker
  std::vector<StatsFigure> figures;
  std::string no_sets;  // instead of the figures and the chart; empty: none
  std::optional<ui_kit::PointChartSpec> chart;
  std::string reps_legend;  // empty without point labels
  std::string best_legend;

  // The muscles view; rows empty on the exercise view.
  std::string sets_header, main_legend, helping_legend, last_header, average_header;
  std::vector<MuscleRow> muscles;

  std::function<void(int32_t)> on_mode = {};
  std::function<void(int32_t)> on_range = {};
  std::function<void()> on_picker = {};
};

// Whether two views show the same: everything but the callbacks (the tab is built again only when not).
bool has_same_content(const StatsView& a, const StatsView& b);

// The view without its callbacks. is_light: the muscle groups' colours of that appearance.
StatsView make_stats_view(const TrainingState& state, const StatsChoice& choice, const calendar::Date& today,
                          bool is_light);

}  // namespace history::ui
