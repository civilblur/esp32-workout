#pragma once
// What the HOME screen shows (Home.dc.html): plain words and data, chosen by app::ui::make_home_view, and what its
// split bar does (set by the controller).
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "journal/model/record.h"
#include "ui_kit/widget_specs.h"

namespace history::ui {

// The one warning under LAST SESSION: a storage problem, the reminder or its heads-up.
struct HomeNotice {
  std::string label;
  std::string text;
};

// The split bar at HOME's foot (GLOSSARY "Split bar"): the routine up next, or the running session.
struct HomeCard {
  std::string label;         // "Next", "In progress"
  std::string routine_name;  // the user's own text, or BACK TO SESSION for a session whose routine is gone; empty: none
  std::string variant_tag;   // "B1"; empty: none
  std::string detail;        // the reason, or the running session's sets; empty: none
  std::string short_detail;  // a shorter reason for when detail doesn't fit beside the label; empty: none (then no
                             // reason shows)
  bool can_open = false;     // the main part opens routine_id's session (running: the running session's screen)
  bool has_other = false;    // the chevron part, opening OTHER ROUTINE (another routine to start)
  bool is_enabled = true;    // false: the main part is dim and takes no tap (the journal can't take a set); OTHER
                             // ROUTINE still opens a session screen, to look
  std::optional<journal::RecordId> routine_id;  // what the main part opens, and its variant
  int32_t variant_index = -1;
};

struct HomeView {
  std::string week_label;
  std::string week_value;
  std::string week_unit;  // "/ 2"
  std::string last_label;
  std::string last_value;  // the days; "Today"; without a session (has_last false): "None yet"
  std::string last_unit;
  bool has_last = false;
  bool is_last_figure = false;   // last_value is the days, a figure (readout); else words ("Today", "None yet")
  bool is_last_overdue = false;  // the reminder is due: the last session's value in the warning colour
  std::optional<HomeNotice> notice;
  ui_kit::HeatMapSpec heat_map;
  std::optional<HomeCard> card;
  std::function<void()> on_action;
  std::function<void()> on_other;
};

}  // namespace history::ui
