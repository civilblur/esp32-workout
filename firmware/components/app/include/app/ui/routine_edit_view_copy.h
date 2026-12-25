#pragma once
// The routine editor's words. No LVGL: the host tests build it.
#include <cstddef>
#include <cstdint>

#include "history/model/training_state.h"
#include "routines/model/routine_draft.h"
#include "routines/ui/routine_edit_view.h"

namespace app::ui {

inline constexpr size_t kMaxNewExerciseNameBytes = 40;

// The views without their callbacks. A hidden exercise's entry is not shown (the draft keeps it).
routines::ui::RoutineEditView make_routine_edit_view(const routines::RoutineDraft& draft,
                                                     const history::TrainingState& state, bool is_reordering,
                                                     int32_t next_variant);
routines::ui::AddExerciseView make_add_exercise_view(const routines::RoutineDraft& draft,
                                                     const history::TrainingState& state);
routines::ui::TypeView make_type_view(const routines::RoutineDraft& draft, const history::TrainingState& state);

}  // namespace app::ui
