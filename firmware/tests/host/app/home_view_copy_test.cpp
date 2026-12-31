#include <algorithm>

#include "app/ui/home_view_copy.h"
#include "doctest/doctest.h"
#include "history_test_support.h"
#include "suggestion/model/suggestion.h"

using namespace test_support;
using app::ui::make_home_view;

namespace {

constexpr int64_t kMinuteMs = 60'000;

journal::JournalStatus make_status(journal::JournalState state = journal::JournalState::ok, int64_t used = 0) {
  return {state, used, 1024 * 1024};
}

history::ui::HomeView build(const history::TrainingState& state, int64_t now_ms,
                            const journal::JournalStatus& status = make_status(),
                            const reminder::ReminderView& reminder = {}) {
  return make_home_view(history::make_home_summary(state, {now_ms, false}), suggestion::suggest_next(state, now_ms),
                        reminder, status, state);
}

}  // namespace

TEST_CASE("home_view: the week and the last session") {
  history::TrainingState state = make_seed_state();
  const auto routine = state.routines.front().id;
  add_done(state, routine, 0, make_december_ms(22));
  const auto view = build(state, make_december_ms(24));
  CHECK(view.week_value == "1");
  CHECK(view.week_unit == "/ 2");
  CHECK(view.has_last);
  CHECK(view.last_value == "2");
  CHECK(view.last_unit == "days ago");
  CHECK(build(state, make_december_ms(23)).last_unit == "day ago");

  CHECK(view.is_last_figure);
  // Today is a word, not a figure: it takes the words' size, so only numbers are read as big as THIS WEEK.
  const auto today = build(state, make_december_ms(22, 13));
  CHECK(today.last_value == "Today");
  CHECK(today.last_unit.empty());
  CHECK_FALSE(today.is_last_figure);
}

TEST_CASE("home_view: no session yet") {
  const auto view = build(make_seed_state(), make_december_ms(24));
  CHECK_FALSE(view.has_last);
  CHECK_FALSE(view.is_last_figure);
  CHECK(view.last_value == "None yet");
  CHECK(view.week_value == "0");
  REQUIRE(view.card);
  CHECK(view.card->label == "Next");
  // The plain rotation says nothing NEXT doesn't: no reason line.
  CHECK(view.card->detail.empty());
  CHECK(view.card->can_open);
  CHECK(view.card->has_other);
}

TEST_CASE("home_view: the notice by priority") {
  const history::TrainingState state = make_seed_state();
  const int64_t now = make_december_ms(24);
  const reminder::ReminderView due{reminder::Notice::reminder, 4, -1};
  const int64_t total = 1024 * 1024;
  using journal::JournalState;
  const auto text = [&](const journal::JournalStatus& status, const reminder::ReminderView& reminder) {
    const auto view = build(state, now, status, reminder);
    return view.notice ? view.notice->label + ": " + view.notice->text : std::string();
  };

  CHECK(text(make_status(JournalState::unavailable, total), due) ==
        "Storage: Can't read the log. Nothing was erased");
  CHECK(text(make_status(JournalState::read_only, total), due) ==
        "Storage: Newer log. Update the firmware");
  CHECK(text(make_status(JournalState::ok, total - journal::kSetReserveBytes + 1), due) ==
        "Storage: Log full. New sets can't be saved");
  CHECK(text(make_status(JournalState::ok, total * 80 / 100 + 1), due) ==
        "Storage: Log 80 % full. Sets stop when full");
  // The reminder says what to do, not the days again: LAST SESSION shows those, in the warning colour.
  CHECK(text(make_status(), due) == "Reminder: Train today");
  CHECK(text(make_status(), {reminder::Notice::heads_up, 2, 1}) == "Heads-up: Train by tomorrow");
  CHECK(text(make_status(), {reminder::Notice::heads_up, 2, 3}) == "Heads-up: Train within 3 days");
  CHECK(text(make_status(), {}).empty());
}

TEST_CASE("home_view: the reminder's line, HOME's notice and the takeover's") {
  CHECK(app::ui::make_reminder_line({reminder::Notice::reminder, 3, 0}) == "Train today");
  CHECK(app::ui::make_reminder_line({reminder::Notice::heads_up, 2, 1}) == "Train by tomorrow");
  CHECK(app::ui::make_reminder_line({reminder::Notice::heads_up, 1, 2}) == "Train within 2 days");
  CHECK(app::ui::make_reminder_line({}).empty());
}

TEST_CASE("home_view: the reminder takeover's words (ReminderTakeover.dc.html)") {
  const reminder::ui::TakeoverView due = app::ui::make_takeover_view({reminder::Notice::reminder, 3, 0});
  CHECK(due.figure_label == "Last session");
  CHECK(due.days == "3");
  CHECK(due.unit == "days ago");
  CHECK(due.is_overdue);
  CHECK(due.kind == "Reminder");
  CHECK(due.message == "Train today");
  CHECK(due.dismiss == "Dismiss");
  const reminder::ui::TakeoverView heads_up = app::ui::make_takeover_view({reminder::Notice::heads_up, 1, 1});
  CHECK(heads_up.days == "1");
  CHECK(heads_up.unit == "day ago");
  CHECK_FALSE(heads_up.is_overdue);
  CHECK(heads_up.kind == "Heads-up");
  CHECK(heads_up.message == "Train by tomorrow");
}

TEST_CASE("home_view: a journal that can't be written disables the bar's main part") {
  const history::TrainingState state = make_seed_state();
  const int64_t now = make_december_ms(24);
  CHECK(build(state, now).card->is_enabled);
  CHECK_FALSE(build(state, now, make_status(journal::JournalState::unavailable)).card->is_enabled);
  CHECK_FALSE(build(state, now, make_status(journal::JournalState::read_only)).card->is_enabled);
}

TEST_CASE("home_view: a due reminder marks the last session overdue") {
  history::TrainingState state = make_seed_state();
  add_done(state, state.routines.front().id, 0, make_december_ms(20));
  const int64_t now = make_december_ms(24);
  CHECK_FALSE(build(state, now).is_last_overdue);
  CHECK_FALSE(build(state, now, make_status(), {reminder::Notice::heads_up, 4, 1}).is_last_overdue);
  const auto due = build(state, now, make_status(), {reminder::Notice::reminder, 4, -1});
  CHECK(due.is_last_overdue);
  REQUIRE(due.notice);
  CHECK(due.notice->text == "Train today");
  // A storage problem still shows, and the days stay marked.
  const auto both = build(state, now, make_status(journal::JournalState::unavailable), {reminder::Notice::reminder, 4, -1});
  REQUIRE(both.notice);
  CHECK(both.notice->label == "Storage");
  CHECK(both.is_last_overdue);
  CHECK(app::ui::get_home_view_key(due) != app::ui::get_home_view_key(build(state, now)));
}

TEST_CASE("home_view: the next routine") {
  const history::TrainingState state = make_seed_state();
  const auto view = build(state, make_december_ms(24));
  const routines::Routine& routine = state.routines.front();
  REQUIRE(view.card);
  CHECK(view.card->routine_name == routine.name);
  CHECK(view.card->variant_tag == routines::get_variant_tag(routine, 0));
  CHECK(view.card->can_open);
  CHECK(view.card->has_other);
}

TEST_CASE("home_view: OTHER ROUTINE only with another routine to start") {
  history::TrainingState state = make_seed_state();
  REQUIRE(state.routines.size() == 2);
  CHECK(build(state, make_december_ms(24)).card->has_other);
  // The one left is the suggestion itself: nothing other to offer.
  state.routines[1].is_hidden = true;
  const auto alone = build(state, make_december_ms(24));
  CHECK(alone.card->routine_id == state.routines.front().id);
  CHECK_FALSE(alone.card->has_other);
  // An emptied routine can't be started, so it is no other one either.
  state.routines[1].is_hidden = false;
  state.routines[1].entries.clear();
  state.routines[1].variants.clear();
  CHECK_FALSE(build(state, make_december_ms(24)).card->has_other);
}

TEST_CASE("home_view: the running session") {
  history::TrainingState state = make_seed_state();
  const auto& routine = state.routines[1];
  const int64_t now = make_december_ms(24);
  const auto session = add_session(state, now - 20 * kMinuteMs, routine.id, 0);
  for (int i = 0; i < 4; ++i) {
    add_set(state, session, routine.entries.front().exercise_id, now - 12 * kMinuteMs - i);
  }
  const auto view = build(state, now);
  REQUIRE(view.card);
  CHECK(view.card->label == "In progress");
  CHECK(view.card->detail == "4 sets logged · 12 min ago");
  CHECK(view.card->can_open);
  CHECK_FALSE(view.card->has_other);
  CHECK(app::ui::make_pill_text(history::make_home_summary(state, {now, false}), state) ==
        routine.name + " · " + routines::get_variant_tag(routine, 0));

  state.sets.resize(1);
  CHECK(build(state, now).card->detail == "1 set logged · 12 min ago");
}

TEST_CASE("home_view: no routines") {
  history::TrainingState state = make_seed_state();
  state.routines.clear();
  const auto view = build(state, make_december_ms(24));
  REQUIRE(view.card);
  CHECK(view.card->detail == "No routines yet");
  CHECK_FALSE(view.card->can_open);
  CHECK_FALSE(view.card->has_other);
  CHECK(app::ui::make_pill_text(history::make_home_summary(state, {make_december_ms(24), false}), state).empty());
}

TEST_CASE("home_view: the reason line") {
  history::TrainingState state = make_seed_state();
  state.routines.clear();
  state.rotation = {};
  const auto chest = add_routine(state, {exercises::MuscleGroup::chest, exercises::MuscleGroup::core});
  add_done(state, chest, -1, make_december_ms(19));
  CHECK(build(state, make_december_ms(24)).card->detail == "Chest and abs / core rested 5 days");
  // Trained an hour ago by another, older-ranked session: nothing rested, so no reason.
  const int64_t now = make_december_ms(24);
  add_done(state, chest, -1, now - 3 * 60 * kMinuteMs);
  CHECK(build(state, now).card->detail.empty());
}

TEST_CASE("home_view: a long reason has a short form for a narrow bar") {
  history::TrainingState state = make_seed_state();
  state.routines.clear();
  state.rotation = {};
  const auto routine = add_routine(state, {exercises::MuscleGroup::core, exercises::MuscleGroup::hamstrings});
  suggestion::Suggestion longest{.routine_id = routine, .variant_index = -1,
                                 .reason = suggestion::Reason::rested,
                                 .rested_groups = {exercises::MuscleGroup::core, exercises::MuscleGroup::hamstrings},
                                 .rested_days = 100};
  const auto view = make_home_view(history::make_home_summary(state, {make_december_ms(24), false}), longest, {},
                                   make_status(), state);
  REQUIRE(view.card);
  CHECK(view.card->detail == "Abs / core and hamstrings rested 100 days");
  CHECK(view.card->short_detail == "Abs / core rested 100 days");
  // One group: nothing shorter to say.
  longest.rested_groups.pop_back();
  const auto one = make_home_view(history::make_home_summary(state, {make_december_ms(24), false}), longest, {},
                                  make_status(), state);
  CHECK(one.card->detail == "Abs / core rested 100 days");
  CHECK(one.card->short_detail.empty());
}

TEST_CASE("home_view: the key names the routine and the variant the button opens") {
  const history::TrainingState state = make_seed_state();
  const auto view = build(state, make_december_ms(24));
  REQUIRE(view.card);
  CHECK(view.card->routine_id == state.routines.front().id);
  CHECK(view.card->variant_index == 0);
  const std::string key = app::ui::get_home_view_key(view);
  CHECK(app::ui::get_home_view_key(view) == key);
  auto other = view;
  other.card->routine_id = state.routines[1].id;
  CHECK(app::ui::get_home_view_key(other) != key);
  other = view;
  other.card->variant_index = 1;
  CHECK(app::ui::get_home_view_key(other) != key);
}

TEST_CASE("home_view: a running session without its routine opens what it logged") {
  history::TrainingState state = make_seed_state();
  const int64_t now = make_december_ms(24);
  const auto routine = state.routines[1];
  const auto session = add_session(state, now - 20 * kMinuteMs, routine.id, 0);
  add_set(state, session, routine.entries.front().exercise_id, now - 12 * kMinuteMs);
  const auto summary = [&] { return history::make_home_summary(state, {now, false}); };
  CHECK(app::ui::can_open_running(summary(), state));

  std::erase_if(state.routines, [&](const auto& each) { return each.id == routine.id; });  // not received yet
  const auto view = build(state, now);
  REQUIRE(view.card);
  CHECK(view.card->label == "In progress");
  CHECK(view.card->detail == "1 set logged · 12 min ago");
  CHECK(view.card->routine_name == "Back to session");
  CHECK(view.card->can_open);
  CHECK(app::ui::can_open_running(summary(), state));
  CHECK(app::ui::make_pill_text(summary(), state) == "Back to session");

  // Its only logged exercise deleted: nothing to show, no action.
  for (auto& exercise : state.exercises) {
    if (exercise.id == routine.entries.front().exercise_id) exercise.is_hidden = true;
  }
  CHECK_FALSE(build(state, now).card->can_open);
  CHECK_FALSE(app::ui::can_open_running(summary(), state));
}

TEST_CASE("home_view: a routine emptied in the editor is not offered") {
  history::TrainingState state = make_seed_state();
  auto& first = state.routines.front();
  first.entries.clear();
  first.variants.clear();
  const auto view = build(state, make_december_ms(24));
  REQUIRE(view.card);
  CHECK(view.card->routine_id == state.routines[1].id);
}

TEST_CASE("home_view: a running variant with nothing to show opens what it logged") {
  history::TrainingState state = make_seed_state();
  const int64_t now = make_december_ms(24);
  auto& routine = state.routines[1];
  const auto session = add_session(state, now - 20 * kMinuteMs, routine.id, 0);
  add_set(state, session, routine.entries.front().exercise_id, now - 12 * kMinuteMs);
  routine.entries.clear();
  routine.variants[0].clear();  // the other variant still has its own
  const auto summary = history::make_home_summary(state, {now, false});
  CHECK(app::ui::can_open_running(summary, state));
  CHECK(build(state, now).card->can_open);
}

TEST_CASE("home: the pill follows the live session before its pull") {
  history::TrainingState state = make_seed_state();
  const auto& own_routine = state.routines.front();
  const auto& other_routine = state.routines.back();
  REQUIRE(own_routine.id != other_routine.id);
  const int64_t start = make_december_ms(24, 9);
  // The board's own running session of the first routine, one set.
  const auto own = add_session(state, start, own_routine.id, 0);
  add_set(state, own, own_routine.entries.front().exercise_id, start);
  // The server's decision: another device's session of the last routine (B2), canonical, not pulled yet.
  session::LiveState live;
  auto& shown = live.session.emplace();
  shown.id = journal::RecordId::parse_hex("5555555555555555555555555555555a").value();
  shown.twins = {own};  // the board's set counts with the group
  shown.routine_id = other_routine.id;
  shown.variant_index = 1;
  shown.started_at_ms = start - 2 * kMinuteMs;
  shown.last_set_id = journal::RecordId::parse_hex("5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e").value();
  shown.last_logged_at_ms = start + 5 * kMinuteMs;
  shown.ends_at_ms = shown.last_logged_at_ms + 120 * kMinuteMs;
  const int64_t now_ms = start + 8 * kMinuteMs;

  const history::HomeSummary summary = history::make_home_summary(state, {now_ms, false}, &live);
  REQUIRE(summary.running.has_value());
  CHECK(summary.running->session_id == shown.id);
  CHECK(summary.running->routine_id == other_routine.id);
  CHECK(summary.running->variant_index == 1);
  CHECK(summary.running->set_count == 2);  // the board's set in a twin, and the shown last set it hasn't pulled
  CHECK(summary.running->minutes_since_last_set == 3);
  CHECK(summary.running->ends_at_ms == shown.ends_at_ms);
  const std::string tag = routines::get_variant_tag(other_routine, 1);
  CHECK(app::ui::make_pill_text(summary, state) == other_routine.name + (tag.empty() ? "" : " · " + tag));

  // No session in the shown state: none running on HOME, whatever the board's records say.
  const session::LiveState none;
  CHECK_FALSE(history::make_home_summary(state, {now_ms, false}, &none).running.has_value());
  // Without a shown state (the boot screen): the board's own records.
  CHECK(history::make_home_summary(state, {now_ms, false}).running->session_id == own);
}
