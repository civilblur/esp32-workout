#pragma once
// What the session screen (GLOSSARY "Session screen") shows. No LVGL.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "copy/copy.h"
#include "exercises/model/exercise.h"
#include "journal/model/record.h"
#include "session/model/rest_timer.h"
#include "ui_kit/widget_specs.h"

namespace session::ui {

inline constexpr int32_t kMaxWeightG = 500'000;
inline constexpr int32_t kMaxReps = 100;

// One exercise of the list.
struct SessionRow {
  std::string name;  // the user's own text
  std::string tag;   // the variant it belongs to ("B1"); empty: none
  std::vector<exercises::MuscleGroup> primary, secondary;
  std::vector<ui_kit::MarkTone> marks;  // one per set: the target's, and any beyond it
  bool is_selected = false;
  bool is_complete = false;
};

// The selected exercise's next set.
struct SessionForm {
  std::string title;  // the exercise's name
  std::string set_label;
  std::vector<ui_kit::MarkTone> marks;
  std::string weight_label;
  std::string weight;
  std::string unit;
  std::string reps_label;
  std::string reps;
  bool can_less_weight = false;
  bool can_more_weight = false;
  bool can_less_reps = false;
  bool can_more_reps = false;
  bool has_dumbbell = false;
  std::string log_label;
  bool is_log_enabled = true;
  std::string undo_label;
  std::string undo_detail;
  bool can_undo = false;
  std::optional<std::string> error;
};

struct SessionRest {
  bool is_shown = false;
  bool is_over = false;
  std::string time;
  int32_t permille = 0;
  std::string add_minute_label;
};

struct SessionView {
  std::string home_label;
  std::vector<SessionRow> rows;
  SessionForm form;
  SessionRest rest;
  std::vector<std::string> variant_tags;  // empty: the routine has no variants
  int32_t variant_index = -1;
  bool can_switch_variant = true;  // false while LOG is disabled: the write in flight carries the variant
  std::function<void(int32_t)> on_row, on_variant;
  std::function<void()> on_home, on_less_weight, on_more_weight, on_less_reps, on_more_reps, on_log, on_menu, on_undo,
      on_add_minute, on_how_to, on_dumbbell;
};

struct SessionItemInput {
  const exercises::Exercise* exercise = nullptr;  // never null
  std::string tag;
  int32_t done = 0;    // its sets in the running session
  int32_t target = 0;  // the routine's
};

// The last set of the selected exercise in the running session: what UNDO takes away.
struct SessionLastSet {
  int32_t set_number = 1;
  int32_t weight_g = 0;
  int32_t reps = 0;
};

struct SessionModelInput {
  std::vector<SessionItemInput> items;
  int32_t selected = 0;  // an index of items
  int32_t weight_g = 0;  // the form's
  int32_t reps = 0;
  RestView rest;
  std::optional<copy::CopyId> error;
  // Unavailable or read-only: LOG and the menu are off from the start, and the form says why.
  journal::JournalState journal_state = journal::JournalState::ok;
  bool is_busy = false;  // a write in flight, or the hold-off after a saved set
  std::optional<SessionLastSet> undo;
  std::vector<std::string> variant_tags;
  int32_t variant_index = -1;
};

// The view without its callbacks.
SessionView make_session_view(const SessionModelInput& input);

}  // namespace session::ui
