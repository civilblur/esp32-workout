// make_exercise_edit_view and the layers' views: see app/ui/exercise_edit_view_copy.h.
#include "app/ui/exercise_edit_view_copy.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "app/ui/home_view_copy.h"
#include "copy/copy.h"
#include "copy/time_text.h"

namespace app::ui {
namespace {

using copy::CopyId;
using exercises::Equipment;
using exercises::Exercise;
using exercises::MuscleGroup;

std::string get_word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_word(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

// In the order of Equipment.
constexpr std::array<CopyId, 4> kEquipmentWords{CopyId::equipment_dumbbell, CopyId::equipment_barbell,
                                                CopyId::equipment_bodyweight, CopyId::equipment_machine};

std::string get_equipment_word(Equipment equipment) {
  return get_word(kEquipmentWords[static_cast<size_t>(equipment)]);
}

// The handle the exercise names, while it is there.
const session::Handle* find_own_handle(const Exercise& exercise, const history::TrainingState& state) {
  for (const session::Handle& handle : state.handles) {
    if (!handle.is_hidden && exercise.handle_id == handle.id) return &handle;
  }
  return nullptr;
}

exercises::ui::StepRow make_step(CopyId label, std::string value, int32_t at, int32_t min, int32_t max) {
  return {.label = get_word(label), .value = std::move(value), .can_less = at > min, .can_more = at < max};
}

}  // namespace

std::optional<exercises::ui::ExerciseEditView> make_exercise_edit_view(const routines::RoutineDraft& draft,
                                                                       const history::TrainingState& state,
                                                                       routines::EntryRef ref) {
  const routines::RoutineEntry* entry = routines::find_entry(draft.routine, ref);
  if (entry == nullptr) return std::nullopt;
  const Exercise* exercise = routines::find_draft_exercise(draft, state.exercises, entry->exercise_id);
  if (exercise == nullptr) return std::nullopt;

  exercises::ui::ExerciseEditView view;
  view.back_label = draft.routine.name;
  view.name = exercise->name;
  view.primary = exercise->primary;
  view.secondary = exercise->secondary;
  view.routine_section = format_word(CopyId::in_routine, draft.routine.name);
  view.sets = make_step(CopyId::sets_row, std::to_string(entry->sets), entry->sets, routines::kMinSets,
                        routines::kMaxSets);
  view.reps = make_step(CopyId::reps_row, std::to_string(entry->reps), entry->reps, routines::kMinReps,
                        routines::kMaxReps);
  view.rest = make_step(CopyId::rest_row, copy::to_duration_text(entry->rest_s), entry->rest_s, 0,
                        routines::kMaxRestS);
  view.every_section = get_word(CopyId::in_every_routine);
  view.name_label = get_word(CopyId::name);
  view.equipment_label = get_word(CopyId::equipment_row);
  view.equipment = get_equipment_word(exercise->equipment);
  if (exercise->equipment == Equipment::dumbbell) {
    view.handle_label = get_word(CopyId::handle);
    const session::Handle* handle = find_own_handle(*exercise, state);
    view.handle = handle != nullptr ? handle->name : get_word(CopyId::default_handle);
  }
  view.primary_label = get_word(CopyId::primary_group);
  view.primary_name = get_word(get_group_copy(exercise->primary));
  view.note_label = get_word(CopyId::note_row);
  view.note = exercise->note;
  view.how_label = get_word(CopyId::how_to);
  const int32_t steps = exercises::count_steps(exercise->how);
  view.how = steps == 0   ? get_word(CopyId::steps_none)
             : steps == 1 ? get_word(CopyId::steps_one)
                          : format_word(CopyId::steps_count, std::to_string(steps));
  view.secondary_section = get_word(CopyId::secondary_groups);
  for (int32_t index = 0; index < exercises::kMuscleGroupCount; ++index) {
    const auto group = static_cast<MuscleGroup>(index);
    if (group == exercise->primary) continue;
    view.toggles.push_back({.group = group,
                            .words = get_word(get_group_copy(group)),
                            .is_on = std::ranges::find(exercise->secondary, group) != exercise->secondary.end()});
  }
  view.remove_label = format_word(CopyId::remove_from, draft.routine.name);
  view.delete_label = get_word(CopyId::delete_exercise);
  view.delete_question = format_word(CopyId::delete_exercise_question, exercise->name);
  view.delete_action = get_word(CopyId::delete_action);
  return view;
}

exercises::ui::HowToView make_how_to_view(const Exercise& exercise) {
  return {.title = format_word(CopyId::how_to_title, exercise.name),
          .note_label = get_word(CopyId::note_row),
          .steps_label = get_word(CopyId::steps),
          .no_steps = get_word(CopyId::no_steps)};
}

exercises::ui::ChoiceView make_equipment_choices(const Exercise& exercise) {
  exercises::ui::ChoiceView view;
  view.title = get_word(CopyId::equipment_row);
  for (size_t index = 0; index < kEquipmentWords.size(); ++index) {
    view.choices.push_back({.words = get_word(kEquipmentWords[index]),
                            .is_selected = static_cast<size_t>(exercise.equipment) == index});
  }
  return view;
}

exercises::ui::ChoiceView make_handle_choices(const Exercise& exercise, const history::TrainingState& state) {
  exercises::ui::ChoiceView view;
  view.title = get_word(CopyId::handle);
  view.choices.push_back(
      {.words = get_word(CopyId::default_handle), .is_selected = find_own_handle(exercise, state) == nullptr});
  for (const session::Handle& handle : state.handles) {
    if (handle.is_hidden) continue;
    view.choices.push_back({.words = handle.name,
                            .is_own = true,
                            .is_selected = exercise.handle_id == handle.id,
                            .handle_id = handle.id});
  }
  return view;
}

exercises::ui::ChoiceView make_primary_choices(const Exercise& exercise) {
  exercises::ui::ChoiceView view;
  view.title = get_word(CopyId::primary_group);
  for (int32_t index = 0; index < exercises::kMuscleGroupCount; ++index) {
    const auto group = static_cast<MuscleGroup>(index);
    view.choices.push_back(
        {.words = get_word(get_group_copy(group)), .is_selected = group == exercise.primary, .group = group});
  }
  return view;
}

}  // namespace app::ui
