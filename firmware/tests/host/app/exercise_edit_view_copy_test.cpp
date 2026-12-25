#include <algorithm>
#include <string>
#include <vector>

#include "app/ui/exercise_edit_view_copy.h"
#include "doctest/doctest.h"
#include "history_test_support.h"
#include "routines/model/routine_draft.h"

using namespace test_support;
using exercises::Equipment;
using exercises::Exercise;
using exercises::MuscleGroup;
using exercises::ui::ExerciseEditView;
using routines::EntryRef;

namespace {

constexpr EntryRef kPress{-1, 1};  // Routine B's shoulder press

routines::RoutineDraft edit_b(const history::TrainingState& state) {
  return routines::start_draft(state.routines, state.routines[1].id, "New routine", [] { return make_id(9); });
}

journal::RecordId get_press_id(const history::TrainingState& state) { return state.routines[1].entries[1].exercise_id; }

ExerciseEditView build(const history::TrainingState& state, const routines::RoutineDraft& draft, EntryRef ref = kPress) {
  const auto view = app::ui::make_exercise_edit_view(draft, state, ref);
  REQUIRE(view.has_value());
  return *view;
}

void edit_press(const history::TrainingState& state, routines::RoutineDraft& draft,
                const std::function<void(Exercise&)>& edit) {
  routines::edit_exercise(draft, state.exercises, get_press_id(state), edit);
}

std::vector<std::string> get_words(const std::vector<exercises::ui::Choice>& choices) {
  std::vector<std::string> words;
  for (const auto& choice : choices) words.push_back(choice.words);
  return words;
}

bool has_toggle(const ExerciseEditView& view, MuscleGroup group) {
  return std::ranges::any_of(view.toggles, [group](const auto& toggle) { return toggle.group == group; });
}

std::vector<std::string> get_pressed(const ExerciseEditView& view) {
  std::vector<std::string> words;
  for (const auto& toggle : view.toggles) {
    if (toggle.is_on) words.push_back(toggle.words);
  }
  return words;
}

}  // namespace

TEST_CASE("exercise_edit_view: Routine B's shoulder press") {
  const history::TrainingState state = make_seed_state();
  const ExerciseEditView view = build(state, edit_b(state));
  CHECK(view.back_label == "Routine B");
  CHECK(view.name == "Shoulder press");
  CHECK(view.primary == MuscleGroup::shoulders);
  CHECK(view.routine_section == "In Routine B");
  CHECK(view.sets.label == "Sets");
  CHECK(view.sets.value == "3");
  CHECK(view.reps.value == "10");
  CHECK(view.rest.value == "1:30");
  CHECK(view.every_section == "In every routine");
  CHECK(view.name_label == "Name");
  CHECK(view.equipment_label == "Equipment");
  CHECK(view.equipment == "Dumbbell");
  CHECK(view.handle_label == "Handle");
  CHECK(view.handle == "Default handle");
  CHECK(view.primary_label == "Primary group");
  CHECK(view.primary_name == "Shoulders");
  CHECK(view.note_label == "Note");
  CHECK(view.note.empty());
  CHECK(view.how_label == "How to");
  CHECK(view.how == "5 steps");  // the seed's
  CHECK(view.secondary_section == "Secondary groups");
  CHECK(view.toggles.size() == 11);
  CHECK_FALSE(has_toggle(view, MuscleGroup::shoulders));
  CHECK(get_pressed(view) == std::vector<std::string>{"Triceps"});
  CHECK(view.remove_label == "Remove from Routine B");
  CHECK(view.delete_label == "Delete exercise");
  CHECK(view.delete_question == "Delete Shoulder press? Its logged sets stay in your history.");
  CHECK(view.delete_action == "Delete");
}

TEST_CASE("exercise_edit_view: steppers are off at their limits") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft = edit_b(state);
  routines::set_sets(draft, kPress, 1);
  routines::set_reps(draft, kPress, 100);
  routines::set_rest(draft, kPress, 0);
  ExerciseEditView view = build(state, draft);
  CHECK_FALSE(view.sets.can_less);
  CHECK(view.sets.can_more);
  CHECK(view.reps.can_less);
  CHECK_FALSE(view.reps.can_more);
  CHECK_FALSE(view.rest.can_less);
  CHECK(view.rest.value == "0:00");
  routines::set_sets(draft, kPress, 10);
  routines::set_reps(draft, kPress, 1);
  routines::set_rest(draft, kPress, 600);
  view = build(state, draft);
  CHECK_FALSE(view.sets.can_more);
  CHECK_FALSE(view.reps.can_less);
  CHECK_FALSE(view.rest.can_more);
  CHECK(view.rest.value == "10:00");
}

TEST_CASE("exercise_edit_view: a set handle, a deleted one and a 160 byte note") {
  history::TrainingState state = make_seed_state();
  state.handles = session::make_seed_handles();
  const std::string note(160, 'n');
  routines::RoutineDraft draft = edit_b(state);
  edit_press(state, draft, [&](Exercise& exercise) {
    exercise.handle_id = state.handles[0].id;
    exercise.note = note;
  });
  ExerciseEditView view = build(state, draft);
  CHECK(view.handle == "Dumbbell handle");
  CHECK(view.note == note);
  state.handles[0].is_hidden = true;
  CHECK(build(state, draft).handle == "Default handle");
}

TEST_CASE("exercise_edit_view: a bodyweight exercise has no handle row") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft = edit_b(state);
  edit_press(state, draft, [](Exercise& exercise) { exercises::set_equipment(exercise, Equipment::bodyweight); });
  const ExerciseEditView view = build(state, draft);
  CHECK(view.equipment == "Bodyweight");
  CHECK(view.handle_label.empty());
}

TEST_CASE("exercise_edit_view: a new equipment sets the dumbbells and drops the handle (R45)") {
  Exercise exercise;
  exercise.handle_id = make_id(5);
  exercises::set_equipment(exercise, Equipment::barbell);
  CHECK(exercise.equipment == Equipment::barbell);
  CHECK(exercise.dumbbell_count == 1);
  CHECK_FALSE(exercise.handle_id.has_value());
  exercises::set_equipment(exercise, Equipment::dumbbell);
  CHECK(exercise.dumbbell_count == 2);
  // The same one again keeps what was set.
  exercise.dumbbell_count = 1;
  exercise.handle_id = make_id(5);
  exercises::set_equipment(exercise, Equipment::dumbbell);
  CHECK(exercise.dumbbell_count == 1);
  CHECK(exercise.handle_id == make_id(5));
}

TEST_CASE("exercise_edit_view: the short name follows a rename only while it is the default (E13)") {
  Exercise exercise;
  exercise.name = "Curl";
  exercise.short_name = exercises::make_short_name("Curl");
  exercises::rename_exercise(exercise, "Hammer curl");
  CHECK(exercise.name == "Hammer curl");
  CHECK(exercise.short_name == "HAMME");
  exercise.short_name = "HC";
  exercises::rename_exercise(exercise, "Curl");
  CHECK(exercise.short_name == "HC");
}

TEST_CASE("exercise_edit_view: the layers' choices") {
  history::TrainingState state = make_seed_state();
  state.handles = session::make_seed_handles();
  state.handles.push_back({.id = make_id(7), .name = "Thick handle"});
  state.handles.push_back({.id = make_id(8), .name = "Gone", .is_hidden = true});
  const routines::RoutineDraft draft = edit_b(state);
  const Exercise& press = *state.find_exercise(get_press_id(state));

  const auto equipment = app::ui::make_equipment_choices(press);
  CHECK(equipment.title == "Equipment");
  CHECK(get_words(equipment.choices) == std::vector<std::string>{"Dumbbell", "Barbell", "Bodyweight", "Machine"});
  CHECK(equipment.choices[0].is_selected);
  CHECK_FALSE(equipment.choices[1].is_selected);

  const auto handles = app::ui::make_handle_choices(press, state);
  CHECK(handles.title == "Handle");
  CHECK(get_words(handles.choices) ==
        std::vector<std::string>{"Default handle", "Dumbbell handle", "Thick handle"});
  CHECK(handles.choices[0].is_selected);
  CHECK_FALSE(handles.choices[0].handle_id.has_value());
  CHECK(handles.choices[2].handle_id == make_id(7));
  CHECK(handles.choices[2].is_own);

  const auto groups = app::ui::make_primary_choices(press);
  CHECK(groups.title == "Primary group");
  CHECK(groups.choices.size() == 12);
  CHECK(groups.choices[0].words == "Chest");
  CHECK(groups.choices[0].group == MuscleGroup::chest);
  CHECK(groups.choices[2].is_selected);
}

TEST_CASE("exercise_edit_view: no view for an entry that is not there") {
  const history::TrainingState state = make_seed_state();
  const routines::RoutineDraft draft = edit_b(state);
  CHECK_FALSE(app::ui::make_exercise_edit_view(draft, state, {-1, 2}).has_value());  // the variant block
  CHECK_FALSE(app::ui::make_exercise_edit_view(draft, state, {5, 0}).has_value());
  CHECK(app::ui::make_exercise_edit_view(draft, state, {1, 0}).has_value());
}

TEST_CASE("exercise_edit_view: the last entry's place counts the variant block before it") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft = edit_b(state);
  routines::add_new_exercise(draft, -1, "Curl", [] { return make_id(3); });
  const EntryRef ref = routines::get_last_entry(draft.routine, -1);
  CHECK(build(state, draft, ref).name == "Curl");
  routines::add_new_exercise(draft, 1, "Dips", [] { return make_id(4); });
  CHECK(build(state, draft, routines::get_last_entry(draft.routine, 1)).name == "Dips");
  // The block at the end: the new entry is after it.
  routines::RoutineDraft fresh = routines::start_draft(state.routines, std::nullopt, "Arms", [] { return make_id(1); });
  routines::add_variant(fresh);
  routines::add_new_exercise(fresh, -1, "Curl", [] { return make_id(3); });
  CHECK(build(state, fresh, routines::get_last_entry(fresh.routine, -1)).name == "Curl");
}

TEST_CASE("exercise_edit_view: the How to row counts the steps, or says None") {
  const history::TrainingState state = make_seed_state();
  routines::RoutineDraft draft = edit_b(state);
  edit_press(state, draft, [](Exercise& press) { press.how = "1. Up."; });
  CHECK(build(state, draft).how == "1 step");
  edit_press(state, draft, [](Exercise& press) { press.how = "1. Up.\n\n2. Down.\n"; });
  CHECK(build(state, draft).how == "2 steps");
  edit_press(state, draft, [](Exercise& press) { press.how = " \n"; });
  CHECK(build(state, draft).how == "None");
}

TEST_CASE("how_to_view: the layer's words") {
  Exercise press;
  press.name = "Shoulder press";
  const exercises::ui::HowToView view = app::ui::make_how_to_view(press);
  CHECK(view.title == "How to · Shoulder press");
  CHECK(view.note_label == "Note");
  CHECK(view.steps_label == "Steps");
  CHECK(view.no_steps == "No steps yet. Add them in the web app.");
}
