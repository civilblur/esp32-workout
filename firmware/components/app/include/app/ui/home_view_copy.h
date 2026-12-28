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
#include "reminder/ui/takeover_view.h"
#include "suggestion/model/suggestion.h"

namespace app::ui {

// The word for a muscle group.
copy::CopyId get_group_copy(exercises::MuscleGroup group);

// The view without its callbacks. The card is the running session's, else the suggestion's.
history::ui::HomeView make_home_view(const history::HomeSummary& summary,
                                     const std::optional<suggestion::Suggestion>& suggestion,
                                     const reminder::ReminderView& reminder, const journal::JournalStatus& journal,
                                     const history::TrainingState& state);

// The reminder or heads-up notice's line ("Train today", "Train by tomorrow", "Train within 3 days"); empty for none.
// HOME's notice and the reminder takeover both say it.
std::string make_reminder_line(const reminder::ReminderView& reminder);

// The reminder takeover's words for a reminder or heads-up (ReminderTakeover.dc.html), without its callback.
reminder::ui::TakeoverView make_takeover_view(const reminder::ReminderView& reminder);

// Everything the view says and opens, as one text: an equal one is on show already.
std::string get_home_view_key(const history::ui::HomeView& view);

// Whether the running session has a screen to open: its routine is here and has an exercise to show (a web-made
// session or a routine not received yet has none).
bool can_open_running(const history::HomeSummary& summary, const history::TrainingState& state);

// "Routine B · B1" for the running session; empty while none runs.
std::string make_pill_text(const history::HomeSummary& summary, const history::TrainingState& state);

}  // namespace app::ui
