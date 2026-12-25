// make_routine_edit_view and the layers' views: see app/ui/routine_edit_view_copy.h.
#include "app/ui/routine_edit_view_copy.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/ui/routines_view_copy.h"
#include "copy/copy.h"
#include "routines/model/routine.h"

namespace app::ui {
namespace {

using copy::CopyId;
using routines::EntryRef;
using routines::Routine;
using routines::RoutineEntry;
using routines::ui::EditRow;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, std::initializer_list<std::string> values) {
  std::vector<std::string_view> views(values.begin(), values.end());
  return copy::format_copy(id, copy::Language::en, views);
}

// "B1", "B1 or B2", "B1, B2 or B3".
std::string make_block_choice(const Routine& routine) {
  const auto count = static_cast<int32_t>(routine.variants.size());
  std::string tags = routines::get_variant_tag(routine, 0);
  for (int32_t index = 1; index + 1 < count; ++index) tags += ", " + routines::get_variant_tag(routine, index);
  if (count < 2) return tags;
  return format_word(CopyId::variant_choice, {tags, routines::get_variant_tag(routine, count - 1)});
}

// The entry's row; nothing when its exercise is hidden or gone.
std::optional<EditRow> make_row(const routines::RoutineDraft& draft, const history::TrainingState& state,
                                const RoutineEntry& entry) {
  const exercises::Exercise* exercise = routines::find_draft_exercise(draft, state.exercises, entry.exercise_id);
  if (exercise == nullptr || exercise->is_hidden) return std::nullopt;
  EditRow row;
  row.name = exercise->name;
  row.value = format_word(CopyId::sets_reps, {std::to_string(entry.sets), std::to_string(entry.reps)});
  row.primary = {exercise->primary};
  row.secondary = exercise->secondary;
  return row;
}

// The deltas between neighbouring rows shown, and the mark on the one last moved.
void set_moves(std::vector<EditRow>& rows, const routines::RoutineDraft& draft, bool is_reordering) {
  for (size_t index = 0; index < rows.size(); ++index) {
    EditRow& row = rows[index];
    if (index > 0) row.up_delta = rows[index - 1].ref.index - row.ref.index;
    if (index + 1 < rows.size()) row.down_delta = rows[index + 1].ref.index - row.ref.index;
    row.is_moved = is_reordering && draft.last_moved == row.ref;
  }
}

std::vector<EditRow> make_main_rows(const routines::RoutineDraft& draft, const history::TrainingState& state) {
  const Routine& routine = draft.routine;
  std::vector<EditRow> rows;
  int32_t item = 0;  // the place in the list with the variant block in it
  const auto add_block = [&] {
    if (!routine.variants.empty()) {
      rows.push_back({.ref = {-1, item},
                      .is_variant_block = true,
                      .name = get_word(CopyId::variant_row),
                      .value = make_block_choice(routine)});
    }
    ++item;
  };
  for (size_t index = 0; index <= routine.entries.size(); ++index) {
    if (static_cast<int32_t>(index) == routine.variant_position) add_block();
    if (index == routine.entries.size()) break;
    if (auto row = make_row(draft, state, routine.entries[index])) {
      row->ref = {-1, item};
      rows.push_back(std::move(*row));
    }
    ++item;
  }
  return rows;
}

bool has_exercise(const Routine& routine, const journal::RecordId& id) {
  const auto is_it = [&id](const RoutineEntry& entry) { return entry.exercise_id == id; };
  return std::ranges::any_of(routine.entries, is_it) || std::ranges::any_of(routine.variants, [&](const auto& list) {
           return std::ranges::any_of(list, is_it);
         });
}

std::string to_lower(std::string text) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

}  // namespace

routines::ui::RoutineEditView make_routine_edit_view(const routines::RoutineDraft& draft,
                                                     const history::TrainingState& state, bool is_reordering,
                                                     int32_t next_variant) {
  const Routine& routine = draft.routine;
  routines::ui::RoutineEditView view;
  view.back_label = get_word(CopyId::tab_routines);
  view.save_label = get_word(CopyId::save);
  view.unsaved_label = get_word(CopyId::unsaved);
  view.error = get_word(CopyId::save_failed);
  view.discard_question = get_word(CopyId::discard_question);
  view.discard_label = get_word(CopyId::discard);
  view.routine_section = get_word(CopyId::routine_section);
  view.name_label = get_word(CopyId::name);
  view.name = routine.name;
  view.type_label = get_word(CopyId::type_row);
  view.type = get_type_words(routine.type);
  view.exercises_section = get_word(CopyId::exercises_section);
  view.reorder_label = get_word(CopyId::reorder);
  view.add_exercise_label = get_word(CopyId::add_exercise);
  view.variants_section = get_word(CopyId::variants_section);
  view.add_variant_label = get_word(CopyId::add_variant);
  if (!draft.is_new) {
    view.delete_label = get_word(CopyId::delete_routine);
    view.delete_question = format_word(CopyId::delete_routine_question, {routine.name});
    view.delete_action = get_word(CopyId::delete_action);
  }
  view.is_dirty = draft.is_dirty;
  view.can_save = routines::can_save(draft);
  view.is_reordering = is_reordering;

  view.rows = make_main_rows(draft, state);
  set_moves(view.rows, draft, is_reordering);

  for (int32_t block = 0; block < static_cast<int32_t>(routine.variants.size()); ++block) {
    routines::ui::EditVariant variant;
    variant.block = block;
    variant.tag = routines::get_variant_tag(routine, block);
    if (block == next_variant) variant.next_word = get_word(CopyId::next);
    variant.add_label = format_word(CopyId::add_to, {variant.tag});
    const auto& list = routine.variants[static_cast<size_t>(block)];
    for (size_t index = 0; index < list.size(); ++index) {
      if (auto row = make_row(draft, state, list[index])) {
        row->ref = {block, static_cast<int32_t>(index)};
        variant.rows.push_back(std::move(*row));
      }
    }
    set_moves(variant.rows, draft, is_reordering);
    view.variants.push_back(std::move(variant));
  }
  return view;
}

routines::ui::AddExerciseView make_add_exercise_view(const routines::RoutineDraft& draft,
                                                     const history::TrainingState& state) {
  routines::ui::AddExerciseView view;
  view.title = get_word(CopyId::add_exercise);
  view.new_label = get_word(CopyId::new_exercise);
  const Routine& routine = draft.routine;
  const std::string tag =
      format_word(CopyId::in_routine_tag, {routine.short_name.empty() ? routine.name : routine.short_name});

  const auto add = [&](const exercises::Exercise& exercise) {
    if (exercise.is_hidden) return;
    view.rows.push_back({.id = exercise.id,
                         .name = exercise.name,
                         .tag = has_exercise(routine, exercise.id) ? tag : std::string{},
                         .primary = {exercise.primary},
                         .secondary = exercise.secondary});
  };
  for (const exercises::Exercise& exercise : state.exercises) {
    add(*routines::find_draft_exercise(draft, state.exercises, exercise.id));
  }
  // The ones this draft made.
  for (const exercises::Exercise& exercise : draft.exercises) {
    if (state.find_exercise(exercise.id) == nullptr) add(exercise);
  }
  std::ranges::stable_sort(view.rows, {}, [](const routines::ui::ExerciseChoice& row) { return to_lower(row.name); });
  return view;
}

routines::ui::TypeView make_type_view(const routines::RoutineDraft& draft, const history::TrainingState& state) {
  routines::ui::TypeView view;
  view.title = get_word(CopyId::type_row);
  const auto add = [&](const std::string& key, bool is_custom) {
    if (key.empty() || std::ranges::find(view.choices, key, &routines::ui::TypeChoice::key) != view.choices.end()) {
      return;
    }
    view.choices.push_back({.key = key,
                            .words = get_type_words(key),
                            .is_custom = is_custom,
                            .is_selected = key == draft.routine.type});
  };
  for (const char* key : {"full_body", "push", "pull", "legs", "upper", "lower"}) add(key, false);
  for (const Routine& routine : state.routines) {
    if (!routine.is_hidden) add(routine.type, true);
  }
  add(draft.routine.type, true);
  return view;
}

}  // namespace app::ui
