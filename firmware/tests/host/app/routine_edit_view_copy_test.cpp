#include <algorithm>
#include <string>
#include <vector>

#include "app/ui/routine_edit_view_copy.h"
#include "doctest/doctest.h"
#include "history_test_support.h"
#include "routines/model/routine_draft.h"

using namespace test_support;
using routines::ui::EditRow;
using routines::ui::RoutineEditView;

namespace {

routines::RoutineDraft edit(const history::TrainingState& state, size_t index) {
  return routines::start_draft(state.routines, state.routines[index].id, "New routine", [] { return make_id(9); });
}

std::vector<std::string> names(const std::vector<EditRow>& rows) {
  std::vector<std::string> found;
  for (const EditRow& row : rows) found.push_back(row.name);
  return found;
}

RoutineEditView build(const history::TrainingState& state, const routines::RoutineDraft& draft,
                      bool is_reordering = false, int32_t next_variant = 0) {
  return app::ui::make_routine_edit_view(draft, state, is_reordering, next_variant);
}

}  // namespace

TEST_CASE("routine_edit_view: Routine B's rows and values") {
  const history::TrainingState state = make_seed_state();
  const RoutineEditView view = build(state, edit(state, 1));
  CHECK(view.back_label == "ROUTINES");
  CHECK(view.name == "Routine B");
  CHECK(view.type == "Full body");
  CHECK(names(view.rows) ==
        std::vector<std::string>{"Deadlifts", "Shoulder press", "Variant", "Dumbbell reverse raises", "Standing calf raises"});
  CHECK(view.rows[0].value == "3 × 8");
  CHECK(view.rows[2].is_variant_block);
  CHECK(view.rows[2].value == "B1 or B2");
  CHECK_FALSE(view.rows[0].primary.empty());
  REQUIRE(view.variants.size() == 2);
  CHECK(view.variants[0].tag == "B1");
  CHECK(view.variants[0].add_label == "Add to B1");
  CHECK(view.variants[0].next_word == "Next");
  CHECK(view.variants[1].next_word.empty());
  CHECK(view.variants[1].rows.size() == 3);
  CHECK(view.delete_label == "Delete routine");
  CHECK_FALSE(view.is_dirty);
  CHECK_FALSE(view.can_save);
}

TEST_CASE("routine_edit_view: reorder mode's ends are off and the last moved is marked") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft = edit(state, 1);
  routines::move_item(draft, {-1, 3}, -1);
  const RoutineEditView view = build(state, draft, true, 1);
  CHECK(view.is_reordering);
  CHECK(view.rows.front().up_delta == 0);
  CHECK(view.rows.front().down_delta == 1);
  CHECK(view.rows.back().down_delta == 0);
  CHECK(view.rows.back().up_delta == -1);
  CHECK(view.rows[2].name == "Dumbbell reverse raises");
  CHECK(view.rows[2].is_moved);
  CHECK_FALSE(view.rows[1].is_moved);
  CHECK(view.variants[0].rows.front().up_delta == 0);
  CHECK(view.variants[0].rows.back().down_delta == 0);
  CHECK(view.variants[1].next_word == "Next");
  CHECK(view.is_dirty);
  CHECK(view.can_save);
  CHECK_FALSE(build(state, draft, false).rows[2].is_moved);
}

TEST_CASE("routine_edit_view: a hidden exercise is not shown and a move steps over it") {
  history::TrainingState state = make_seed_state();
  const journal::RecordId second = state.routines[1].entries[1].exercise_id;
  std::ranges::find(state.exercises, second, &exercises::Exercise::id)->is_hidden = true;
  const RoutineEditView view = build(state, edit(state, 1), true);
  CHECK(names(view.rows) == std::vector<std::string>{"Deadlifts", "Variant", "Dumbbell reverse raises", "Standing calf raises"});
  CHECK(view.rows[0].down_delta == 2);
  CHECK(view.rows[1].ref.index == 2);
  CHECK(view.rows[1].up_delta == -2);
}

TEST_CASE("routine_edit_view: a new routine has no delete") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft =
      routines::start_draft(state.routines, std::nullopt, "New routine", [] { return make_id(9); });
  routines::rename(draft, "Arms");
  const RoutineEditView view = build(state, draft, false, -1);
  CHECK(view.name == "Arms");
  CHECK(view.delete_label.empty());
  CHECK(view.rows.empty());
  CHECK(view.variants.empty());
  CHECK(view.is_dirty);
  CHECK_FALSE(view.can_save);
}

TEST_CASE("routine_edit_view: the add layer lists every visible exercise by name and marks the routine's") {
  history::TrainingState state = make_seed_state();
  std::ranges::find(state.exercises, std::string("Bench press"), &exercises::Exercise::name)->is_hidden = true;
  const auto view = app::ui::make_add_exercise_view(edit(state, 1), state);
  CHECK(view.title == "Add exercise");
  CHECK(view.new_label == "New exercise");
  CHECK(view.rows.size() == state.exercises.size() - 1);
  CHECK(std::ranges::is_sorted(view.rows, {}, &routines::ui::ExerciseChoice::name));
  const auto find = [&](const std::string& name) {
    return std::ranges::find(view.rows, name, &routines::ui::ExerciseChoice::name);
  };
  CHECK(find("Bench press") == view.rows.end());
  CHECK(find("Deadlifts")->tag == "In B");
  CHECK(find("Sit-ups")->tag == "In B");  // in a variant
}

TEST_CASE("routine_edit_view: the types are the built-in six and any other a routine uses") {
  history::TrainingState state = make_seed_state();
  state.routines[0].type = "Climbing";
  const auto view = app::ui::make_type_view(edit(state, 1), state);
  REQUIRE(view.choices.size() == 7);
  CHECK(view.title == "Type");
  CHECK(view.choices[0].words == "Full body");
  CHECK(view.choices[0].is_selected);
  CHECK(view.choices[6].key == "Climbing");
  CHECK(view.choices[6].is_custom);
}
