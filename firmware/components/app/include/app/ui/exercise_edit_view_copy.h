#pragma once
// The exercise editor's words. No LVGL: the host tests build it.
#include <cstddef>
#include <optional>

#include "exercises/model/exercise.h"
#include "exercises/ui/exercise_edit_view.h"
#include "history/model/training_state.h"
#include "routines/model/routine_draft.h"

namespace app::ui {

inline constexpr size_t kMaxExerciseNameBytes = 40;
inline constexpr size_t kMaxExerciseNoteBytes = 160;

// The views without their callbacks. No view when `ref` names no entry whose exercise is there.
std::optional<exercises::ui::ExerciseEditView> make_exercise_edit_view(const routines::RoutineDraft& draft,
                                                                       const history::TrainingState& state,
                                                                       routines::EntryRef ref);
// The how-to layer's words for exercise.
exercises::ui::HowToView make_how_to_view(const exercises::Exercise& exercise);
// Dumbbell, Barbell, Bodyweight, Machine: a choice's place is its exercises::Equipment.
exercises::ui::ChoiceView make_equipment_choices(const exercises::Exercise& exercise);
// The default, then every handle.
exercises::ui::ChoiceView make_handle_choices(const exercises::Exercise& exercise,
                                              const history::TrainingState& state);
// The 12 groups.
exercises::ui::ChoiceView make_primary_choices(const exercises::Exercise& exercise);

}  // namespace app::ui
