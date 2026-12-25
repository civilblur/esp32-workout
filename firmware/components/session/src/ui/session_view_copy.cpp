// make_session_view: see session/ui/session_view.h.
#include <algorithm>
#include <array>
#include <string_view>

#include "copy/time_text.h"
#include "exercises/model/weight_text.h"
#include "session/ui/session_view.h"

namespace session::ui {
namespace {

using copy::CopyId;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string_view> values) {
  return copy::format_copy(id, copy::Language::en, std::span(values.begin(), values.size()));
}

// A mark per set: done ones, then (on the selected exercise) the one up next, then the open ones.
std::vector<ui_kit::MarkTone> make_marks(const SessionItemInput& item, bool is_selected) {
  std::vector<ui_kit::MarkTone> marks(static_cast<size_t>(std::max(item.target, item.done)), ui_kit::MarkTone::open);
  std::fill_n(marks.begin(), item.done, ui_kit::MarkTone::done);
  if (is_selected && static_cast<size_t>(item.done) < marks.size()) {
    marks[static_cast<size_t>(item.done)] = ui_kit::MarkTone::next;
  }
  return marks;
}

}  // namespace

SessionView make_session_view(const SessionModelInput& input) {
  SessionView view;
  view.home_label = get_word(CopyId::tab_home);
  view.variant_tags = input.variant_tags;
  view.variant_index = input.variant_index;
  view.can_switch_variant = !input.is_busy;
  for (size_t index = 0; index < input.items.size(); ++index) {
    const SessionItemInput& item = input.items[index];
    const bool is_selected = static_cast<int32_t>(index) == input.selected;
    view.rows.push_back({.name = item.exercise->name,
                         .tag = item.tag,
                         .primary = {item.exercise->primary},
                         .secondary = item.exercise->secondary,
                         .marks = make_marks(item, is_selected),
                         .is_selected = is_selected,
                         .is_complete = item.done >= item.target});
  }

  SessionForm& form = view.form;
  if (input.selected >= 0 && static_cast<size_t>(input.selected) < input.items.size()) {
    const SessionItemInput& item = input.items[static_cast<size_t>(input.selected)];
    const std::string next = std::to_string(item.done + 1);
    form.title = item.exercise->name;
    // Past the planned sets there is no "of".
    form.set_label = item.done < item.target ? format_word(CopyId::set_of, {next, std::to_string(item.target)})
                                             : format_word(CopyId::set_extra, {next});
    form.marks = view.rows[static_cast<size_t>(input.selected)].marks;
    form.has_dumbbell = item.exercise->equipment == exercises::Equipment::dumbbell;
    form.log_label = format_word(CopyId::log_set, {next});
  }
  form.weight_label = get_word(CopyId::weight);
  form.weight = exercises::to_kg_text(input.weight_g);
  form.unit = get_word(CopyId::unit_kg);
  form.reps_label = get_word(CopyId::reps);
  form.reps = std::to_string(input.reps);
  form.can_less_weight = input.weight_g > 0;
  form.can_more_weight = input.weight_g < kMaxWeightG;
  form.can_less_reps = input.reps > 0;
  form.can_more_reps = input.reps < kMaxReps;
  const bool can_write = input.journal_state == journal::JournalState::ok;
  form.is_log_enabled = can_write && !input.is_busy;
  form.can_undo = can_write && input.undo.has_value() && !input.is_busy;
  form.undo_label = format_word(CopyId::undo_set, {std::to_string(input.undo ? input.undo->set_number : 1)});
  if (input.undo) {
    form.undo_detail = format_word(CopyId::set_detail, {exercises::to_kg_text(input.undo->weight_g),
                                                        std::to_string(input.undo->reps)});
  }
  if (input.error) form.error = get_word(*input.error);
  // HOME's words: "Try again" after a tap would never work here.
  if (input.journal_state == journal::JournalState::unavailable) form.error = get_word(CopyId::storage_unreadable);
  if (input.journal_state == journal::JournalState::read_only) form.error = get_word(CopyId::storage_read_only);

  // Nothing can be logged after it, and the storage line takes its room.
  view.rest.is_shown = input.rest.is_shown && can_write;
  view.rest.is_over = input.rest.is_over;
  view.rest.permille = input.rest.permille;
  view.rest.time = (input.rest.is_over ? "+" : "") + copy::to_duration_text(input.rest.seconds);
  view.rest.add_minute_label = get_word(CopyId::add_minute);
  return view;
}

}  // namespace session::ui
