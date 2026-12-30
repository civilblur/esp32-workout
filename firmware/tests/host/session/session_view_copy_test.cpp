#include <algorithm>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "history_test_support.h"
#include "session/ui/session_view.h"

using namespace test_support;
using session::ui::make_session_view;
using session::ui::SessionModelInput;
using ui_kit::MarkTone;

namespace {

// Routine B's first variant on the seeds, shoulder press selected: the deadlifts done, one set of shoulder press.
struct Input {
  history::TrainingState state = make_seed_state();
  SessionModelInput input;

  Input() {
    const auto routine = std::ranges::find(state.routines, "B", &routines::Routine::short_name);
    for (const routines::SessionItem& item : routines::get_session_items(*routine, 0)) {
      input.items.push_back({.exercise = state.find_exercise(item.entry.exercise_id),
                             .tag = item.is_variant ? "B1" : "",
                             .done = 0,
                             .target = item.entry.sets});
    }
    input.items[0].done = 3;
    input.items[1].done = 1;
    input.selected = 1;
    input.weight_g = 8000;
    input.reps = 10;
    input.undo = session::ui::SessionLastSet{.set_number = 1, .weight_g = 8000, .reps = 10};
    input.variant_tags = {"B1", "B2"};
    input.variant_index = 0;
  }
};

}  // namespace

TEST_CASE("session_view: the rows in the routine's order, with their marks") {
  const Input given;
  const auto view = make_session_view(given.input);
  std::vector<std::string> names;
  for (const auto& row : view.rows) names.push_back(row.name);
  CHECK(names == std::vector<std::string>{"Deadlifts", "Shoulder press", "Skull crushers", "Biceps curls",
                                          "Russian twists", "Dumbbell reverse raises", "Standing calf raises"});
  REQUIRE(view.rows.size() == 7);
  CHECK(view.rows[0].is_complete);
  CHECK_FALSE(view.rows[0].is_selected);
  CHECK(view.rows[0].marks == std::vector<MarkTone>{MarkTone::done, MarkTone::done, MarkTone::done});
  CHECK(view.rows[1].is_selected);
  CHECK_FALSE(view.rows[1].is_complete);
  CHECK(view.rows[1].marks == std::vector<MarkTone>{MarkTone::done, MarkTone::next, MarkTone::open});
  CHECK(view.rows[2].marks == std::vector<MarkTone>{MarkTone::open, MarkTone::open, MarkTone::open});
  CHECK(view.rows[1].tag.empty());
  CHECK(view.rows[2].tag == "B1");
  CHECK(view.variant_tags == std::vector<std::string>{"B1", "B2"});
}

TEST_CASE("session_view: the form of the selected exercise") {
  const Input given;
  const auto view = make_session_view(given.input);
  CHECK(view.form.title == "Shoulder press");
  CHECK(view.form.set_label == "Set 2 of 3");
  CHECK(view.form.marks == view.rows[1].marks);
  CHECK(view.form.weight == "8");
  CHECK(view.form.weight_label == "Weight (kg)");  // the unit in the label (owner 2026-12-29)
  CHECK(view.form.unit.empty());
  CHECK(view.form.reps == "10");
  CHECK(view.form.has_dumbbell);
  CHECK(view.form.log_label == "Log set 2");
  CHECK(view.form.is_log_enabled);
  CHECK(view.can_switch_variant);
  CHECK(view.form.can_undo);
  CHECK(view.form.undo_label == "Undo set 1");
  CHECK(view.form.undo_detail == "8 kg × 10");
  CHECK_FALSE(view.form.error);
}

TEST_CASE("session_view: after the last set, one more") {
  Input given;
  given.input.items[1].done = 2;
  CHECK(make_session_view(given.input).form.set_label == "Set 3 of 3");
  given.input.items[1].done = 3;
  auto view = make_session_view(given.input);
  CHECK(view.form.log_label == "Log set 4");
  CHECK(view.form.set_label == "Set 4");
  CHECK(view.rows[1].is_complete);
  CHECK(view.rows[1].marks.size() == 3);
  given.input.items[1].done = 4;
  view = make_session_view(given.input);
  CHECK(view.rows[1].marks == std::vector<MarkTone>(4, MarkTone::done));
}

// A write in flight: the set UNDO names may not be the last one any more.
TEST_CASE("session_view: a write in flight disables UNDO") {
  Input given;
  given.input.is_busy = true;
  CHECK_FALSE(make_session_view(given.input).form.can_undo);
}

TEST_CASE("session_view: nothing to undo, a write in flight, an error, the ends of the steppers") {
  Input given;
  given.input.undo.reset();
  given.input.is_busy = true;
  given.input.error = copy::CopyId::log_full;
  given.input.weight_g = 0;
  given.input.reps = 0;
  auto view = make_session_view(given.input);
  CHECK_FALSE(view.form.can_undo);
  CHECK(view.form.undo_detail.empty());
  CHECK_FALSE(view.form.is_log_enabled);
  CHECK_FALSE(view.can_switch_variant);
  CHECK(view.form.error == "Not saved: the training log is full");
  CHECK_FALSE(view.form.can_less_weight);
  CHECK_FALSE(view.form.can_less_reps);
  CHECK(view.form.can_more_weight);
  CHECK(view.form.can_more_reps);
  given.input.weight_g = session::ui::kMaxWeightG;
  given.input.reps = session::ui::kMaxReps;
  view = make_session_view(given.input);
  CHECK(view.form.weight == "500");
  CHECK_FALSE(view.form.can_more_weight);
  CHECK_FALSE(view.form.can_more_reps);
}

TEST_CASE("session_view: the rest, running and over") {
  Input given;
  CHECK_FALSE(make_session_view(given.input).rest.is_shown);
  given.input.rest = {.is_shown = true, .is_over = false, .seconds = 52, .permille = 422};
  auto view = make_session_view(given.input);
  CHECK(view.rest.is_shown);
  CHECK(view.rest.time == "0:52");
  CHECK(view.rest.permille == 422);
  given.input.rest = {.is_shown = true, .is_over = true, .seconds = 8, .permille = 1000};
  view = make_session_view(given.input);
  CHECK(view.rest.is_over);
  CHECK(view.rest.time == "+0:08");
}

TEST_CASE("session_view: a journal that can't take a set disables LOG and the menu, and says why") {
  Input given;
  given.input.journal_state = journal::JournalState::unavailable;
  auto view = make_session_view(given.input);
  CHECK_FALSE(view.form.is_log_enabled);
  CHECK_FALSE(view.form.can_undo);
  CHECK(view.form.error == std::optional<std::string>("Log unreadable. Nothing erased"));

  given.input.journal_state = journal::JournalState::read_only;
  given.input.error = copy::CopyId::log_failed;  // the storage line says more than a refused write
  view = make_session_view(given.input);
  CHECK_FALSE(view.form.is_log_enabled);
  CHECK_FALSE(view.form.can_undo);
  CHECK(view.form.error == std::optional<std::string>("Newer log. Nothing is saved"));
  CHECK(view.can_switch_variant);  // to look
}

TEST_CASE("session_view: the rest shows also under a journal that can't take a set") {
  Input given;
  given.input.rest.is_shown = true;
  CHECK(make_session_view(given.input).rest.is_shown);
  given.input.journal_state = journal::JournalState::read_only;
  CHECK(make_session_view(given.input).rest.is_shown);
}
