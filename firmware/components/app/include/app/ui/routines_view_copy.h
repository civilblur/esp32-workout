#pragma once
// ROUTINES' words. No LVGL: the host tests build it.
#include <optional>
#include <string>

#include "calendar/date.h"
#include "history/model/training_state.h"
#include "routines/ui/routines_view.h"
#include "suggestion/model/suggestion.h"

namespace app::ui {

// A routine's type as shown: a built-in key's word, else the text as stored.
std::string get_type_words(const std::string& type);

// The view without its callbacks: the visible routines, the rotation's first and in its order, the rest by name.
routines::ui::RoutinesView make_routines_view(const history::TrainingState& state,
                                              const std::optional<suggestion::Suggestion>& suggestion,
                                              calendar::Date today);

}  // namespace app::ui
