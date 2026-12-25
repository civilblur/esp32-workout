#pragma once
// What the HOME screen shows (Home.dc.html): plain words and data, chosen by app::ui::make_home_view, and what its
// buttons do (set by the controller).
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "journal/model/record.h"
#include "ui_kit/widget_specs.h"

namespace history::ui {

// The one warning beside the readouts: a storage problem, a reminder or a heads-up.
struct HomeNotice {
  std::string label;
  std::string text;
};

struct HomeCard {
  std::string label;         // "Next", "In progress"
  std::string routine_name;  // the user's own text
  std::string variant_tag;   // "B1"; empty: none
  std::string detail;        // the reason, or the running session's sets; empty: no line
  std::vector<exercises::MuscleGroup> primary;
  std::vector<exercises::MuscleGroup> secondary;  // without the primary ones
  std::string action;                             // empty: no button
  bool has_other = false;                         // OTHER ROUTINE beside the action
  bool is_action_enabled = true;
  std::optional<journal::RecordId> routine_id;  // what the action opens, and its variant
  int32_t variant_index = -1;
};

struct HomeView {
  std::string week_label;
  std::string week_value;
  std::string week_unit;  // "/ 2"
  std::string last_label;
  std::string last_value;  // without a session (has_last false): "None yet"
  std::string last_unit;
  bool has_last = false;
  std::optional<HomeNotice> notice;
  ui_kit::HeatMapSpec heat_map;
  std::optional<HomeCard> card;
  std::string other_label;
  std::function<void()> on_action;
  std::function<void()> on_other;
};

}  // namespace history::ui
