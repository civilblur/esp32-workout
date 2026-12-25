#include <algorithm>

#include "app/ui/routines_view_copy.h"
#include "doctest/doctest.h"
#include "history_test_support.h"
#include "suggestion/model/suggestion.h"

using namespace test_support;
using app::ui::make_routines_view;
using routines::ui::RoutineRow;
using routines::ui::RoutinesView;

namespace {

RoutinesView build(const history::TrainingState& state, int64_t now_ms = make_december_ms(24)) {
  return make_routines_view(state, suggestion::suggest_next(state, now_ms), kToday);
}

const RoutineRow* find_row(const RoutinesView& view, const std::string& name) {
  const auto found = std::ranges::find(view.rows, name, &RoutineRow::name);
  return found == view.rows.end() ? nullptr : &*found;
}

}  // namespace

TEST_CASE("routines_view: the rotation's tags by round, the suggestion's marked") {
  history::TrainingState state = make_seed_state();
  add_done(state, state.routines[0].id, 0, make_december_ms(22));
  const auto view = build(state);
  CHECK(view.rotation_tags == std::vector<std::string>{"A1", "B1", "A2", "B2"});
  CHECK(view.next_tag_index == 1);
}

TEST_CASE("routines_view: a routine without variants comes once per round, by its short name") {
  history::TrainingState state = make_seed_state();
  const auto arms = add_routine(state, {exercises::MuscleGroup::biceps});
  state.routines.back().name = "Arms quick";
  state.routines.back().short_name = "C";
  state.rotation.routine_ids.push_back(arms);
  CHECK(build(state).rotation_tags == std::vector<std::string>{"A1", "B1", "C", "A2", "B2", "C"});
}

TEST_CASE("routines_view: a row's name, type, variants and next tag") {
  history::TrainingState state = make_seed_state();
  add_done(state, state.routines[0].id, 0, make_december_ms(22));
  const auto view = build(state);
  REQUIRE(view.rows.size() == 2);
  CHECK(view.rows[0].name == "Routine A");
  CHECK(view.rows[0].next_tag.empty());
  CHECK(view.rows[1].next_tag == "Next: B1");
  CHECK(view.rows[1].detail == "Full body · variants B1, B2");
  CHECK_FALSE(view.rows[1].primary.empty());
  for (const auto group : view.rows[1].secondary) {
    CHECK(std::ranges::find(view.rows[1].primary, group) == view.rows[1].primary.end());
  }
}

TEST_CASE("routines_view: every type key has its words, any other type is shown as stored") {
  history::TrainingState state = make_seed_state();
  const std::pair<const char*, const char*> types[] = {
      {"full_body", "Full body"}, {"push", "Push"},   {"pull", "Pull"},         {"legs", "Legs"},
      {"upper", "Upper"},         {"lower", "Lower"}, {"strength", "strength"}};
  for (const auto& [key, words] : types) {
    state.routines[0].type = key;
    state.routines[0].variants.clear();
    state.routines[0].variant_position = -1;
    CHECK(find_row(build(state), "Routine A")->detail == std::string(words) + " · no variants");
  }
}

TEST_CASE("routines_view: last done is the newest counted session's day and variant") {
  history::TrainingState state = make_seed_state();
  const auto b = state.routines[1].id;
  add_done(state, b, 0, make_december_ms(14));
  add_done(state, b, 1, make_december_ms(20));
  const auto view = build(state);
  CHECK(find_row(view, "Routine B")->last_done == "4 days ago · B2");
  CHECK(find_row(view, "Routine A")->last_done == "Never");
}

TEST_CASE("routines_view: a routine without variants has its day alone") {
  history::TrainingState state = make_seed_state();
  const auto arms = add_routine(state, {exercises::MuscleGroup::biceps});
  state.routines.back().name = "Arms quick";
  add_done(state, arms, -1, make_december_ms(3));
  CHECK(find_row(build(state), "Arms quick")->last_done == "3 weeks ago");
}

TEST_CASE("routines_view: a session that is not counted is no day") {
  history::TrainingState state = make_seed_state();
  const auto b = state.routines[1].id;
  add_done(state, b, 0, make_december_ms(14));
  add_done(state, b, 1, make_december_ms(22));
  state.sessions.back().is_hidden = true;
  CHECK(find_row(build(state), "Routine B")->last_done == "10 days ago · B1");
}

TEST_CASE("routines_view: rotation order first, then by name; a hidden routine is nowhere") {
  history::TrainingState state = make_seed_state();
  add_routine(state, {exercises::MuscleGroup::core});
  state.routines.back().name = "Zed";
  add_routine(state, {exercises::MuscleGroup::core});
  state.routines.back().name = "Arms";
  std::swap(state.rotation.routine_ids[0], state.rotation.routine_ids[1]);
  auto view = build(state);
  std::vector<std::string> names;
  for (const RoutineRow& row : view.rows) names.push_back(row.name);
  CHECK(names == std::vector<std::string>{"Routine B", "Routine A", "Arms", "Zed"});

  state.routines[0].is_hidden = true;  // Routine A
  view = build(state);
  CHECK(find_row(view, "Routine A") == nullptr);
  CHECK(view.rotation_tags == std::vector<std::string>{"B1", "B2"});
}

TEST_CASE("routines_view: no rotation, no tags") {
  history::TrainingState state = make_seed_state();
  state.rotation.routine_ids.clear();
  const auto view = build(state);
  CHECK(view.rotation_tags.empty());
  CHECK(view.next_tag_index == -1);
  CHECK(view.rows.size() == 2);
}

TEST_CASE("routines_view: an empty type is left out of the detail") {
  history::TrainingState state = make_seed_state();
  state.routines[0].type.clear();
  CHECK(find_row(build(state), "Routine A")->detail == "variants A1, A2");
  state.routines[0].variants.clear();
  CHECK(find_row(build(state), "Routine A")->detail == "no variants");
}

TEST_CASE("routines_view: without variants or a short name the row says Next alone, the rotation the name") {
  history::TrainingState state = make_seed_state();
  const auto arms = add_routine(state, {exercises::MuscleGroup::biceps});
  state.routines.back().name = "Arms quick";
  state.rotation.routine_ids = {arms};
  const auto view = build(state);
  CHECK(view.rotation_tags == std::vector<std::string>{"Arms quick"});
  CHECK(view.next_tag_index == 0);
  CHECK(find_row(view, "Arms quick")->next_tag == "Next");

  state.routines.back().short_name = "C";
  CHECK(find_row(build(state), "Arms quick")->next_tag == "Next: C");
}

TEST_CASE("routines_view: a row's muscles are the entries' and every variant's, hidden exercises left out") {
  using exercises::MuscleGroup;
  history::TrainingState state = make_seed_state();
  const auto id = add_routine(state, {MuscleGroup::chest, MuscleGroup::calves});
  const auto in_first = add_exercise(state, MuscleGroup::biceps);
  const auto in_second = add_exercise(state, MuscleGroup::core);
  state.exercises[state.exercises.size() - 2].secondary = {MuscleGroup::chest, MuscleGroup::forearms};
  routines::Routine& routine = state.routines.back();
  routine.name = "Mixed";
  routine.variant_position = 2;
  routine.variants = {{{.exercise_id = in_first}}, {{.exercise_id = in_second}}};
  for (exercises::Exercise& exercise : state.exercises) {
    if (exercise.id == routine.entries[1].exercise_id) exercise.is_hidden = true;  // the calves one
  }
  REQUIRE(state.find_routine(id) != nullptr);
  const RoutineRow row = *find_row(build(state), "Mixed");
  CHECK(row.primary == std::vector{MuscleGroup::chest, MuscleGroup::biceps, MuscleGroup::core});
  CHECK(row.secondary == std::vector{MuscleGroup::forearms});
}

TEST_CASE("routines_view: a routine without a visible exercise is out of the rotation line, not of the list") {
  history::TrainingState state = make_seed_state();
  auto& first = state.routines.front();
  first.entries.clear();
  first.variants.clear();
  const auto view = build(state);
  CHECK(view.rotation_tags == std::vector<std::string>{"B1", "B2"});
  CHECK(view.rows.size() == 2);
}
