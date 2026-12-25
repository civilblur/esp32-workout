#pragma once
// HOME's words (GLOSSARY "Session pill" too). No LVGL: the host tests build it.
#include <optional>
#include <string>

#include "copy/copy.h"
#include "exercises/model/muscle_group.h"
#include "history/model/home_summary.h"
#include "history/model/training_state.h"
#include "history/ui/home_view.h"
#include "journal/model/record.h"
#include "reminder/model/reminder.h"
#include "suggestion/model/suggestion.h"

namespace app::ui {

// The word for a muscle group.
copy::CopyId get_group_copy(exercises::MuscleGroup group);

// The view without its callbacks. The card is the running session's, else the suggestion's.
history::ui::HomeView make_home_view(const history::HomeSummary& summary,
                                     const std::optional<suggestion::Suggestion>& suggestion,
                                     const reminder::ReminderView& reminder, const journal::JournalStatus& journal,
                                     const history::TrainingState& state);

// "Routine B · B1" for the running session; empty while none runs.
std::string make_pill_text(const history::HomeSummary& summary, const history::TrainingState& state);

}  // namespace app::ui
