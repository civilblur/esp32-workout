#include "routines/model/routine_draft.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "exercises/model/exercise_record.h"
#include "exercises/model/seed_exercises.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"

using exercises::Exercise;
using exercises::MuscleGroup;
using journal::RecordId;
using journal::RecordKind;
using routines::EntryRef;
using routines::Routine;
using routines::RoutineDraft;

namespace {

constexpr journal::RecordTime kNow{.unix_ms = 1'797'872'520'000, .is_approximate = false};

struct Fixture {
  std::vector<Routine> routines = routines::make_seed_routines();
  std::vector<Exercise> exercises = exercises::make_seed_exercises();
  routines::Rotation rotation = routines::make_seed_rotation();
  uint8_t next_id = 0;

  RecordId make_id() {
    RecordId id;
    id.bytes[15] = ++next_id;
    return id;
  }
  RoutineDraft open(size_t index) {
    return routines::start_draft(routines, routines[index].id, "", [this] { return make_id(); });
  }
  RoutineDraft create(std::string_view name) {
    return routines::start_draft(routines, std::nullopt, name, [this] { return make_id(); });
  }
  const Exercise& find(std::string_view name) const {
    const auto found = std::ranges::find(exercises, name, &Exercise::name);
    REQUIRE(found != exercises.end());
    return *found;
  }
  std::string name_of(const RecordId& id) const {
    const auto found = std::ranges::find(exercises, id, &Exercise::id);
    return found == exercises.end() ? "?" : found->name;
  }
  std::vector<std::string> names(const std::vector<routines::RoutineEntry>& entries) const {
    std::vector<std::string> names;
    for (const auto& entry : entries) names.push_back(name_of(entry.exercise_id));
    return names;
  }
  std::vector<journal::Record> save(const RoutineDraft& draft) const {
    return routines::to_records(draft, exercises, rotation, kNow);
  }
};

Routine decode_routine_record(const journal::Record& record) {
  const auto routine = routines::decode_routine(record);
  REQUIRE(routine.has_value());
  return *routine;
}

}  // namespace

TEST_CASE("routine_draft_test.start_and_save_unchanged_writes_nothing") {
  Fixture f;
  const RoutineDraft draft = f.open(0);
  CHECK(draft.routine == f.routines[0]);
  CHECK_FALSE(draft.is_new);
  CHECK_FALSE(draft.is_dirty);
  CHECK_FALSE(routines::can_save(draft));
  CHECK(f.save(draft).empty());
}

TEST_CASE("routine_draft_test.rename_marks_dirty") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  routines::rename(draft, "Routine A");  // the same name is no change
  routines::rename(draft, "");
  routines::rename(draft, std::string(41, 'x'));
  CHECK(draft.routine.name == "Routine A");
  CHECK_FALSE(draft.is_dirty);
  routines::rename(draft, "Legs day");
  CHECK(draft.routine.name == "Legs day");
  CHECK(draft.routine.short_name == "A");  // an existing routine keeps its short name
  CHECK(draft.is_dirty);
  CHECK(routines::can_save(draft));
  routines::rename(draft, std::string(40, 'x'));
  CHECK(draft.routine.name.size() == 40);
}

TEST_CASE("routine_draft_test.new_routine_short_name") {
  Fixture f;
  RoutineDraft draft = f.create("Arms");
  CHECK(draft.is_new);
  CHECK_FALSE(draft.is_dirty);
  CHECK(draft.routine.id.bytes[15] == 1);
  CHECK(draft.routine.name == "Arms");
  CHECK(draft.routine.short_name == "ARMS");
  CHECK(draft.routine.type == "full_body");
  CHECK(draft.routine.note.empty());
  CHECK(draft.routine.variant_position == -1);
  routines::rename(draft, "Upper body");
  CHECK(draft.routine.short_name == "UPPER");
}

TEST_CASE("routine_draft_test.add_and_remove_entries") {
  Fixture f;
  RoutineDraft draft = f.open(1);  // Deadlifts, Shoulder press, [block], reverse raises, calf raises
  Exercise curl = f.find("Biceps curls");
  curl.sets = 4;
  curl.reps = 12;
  curl.rest_s = 60;
  routines::add_entry(draft, -1, curl);
  CHECK(draft.routine.entries.back() == routines::RoutineEntry{curl.id, 4, 12, 60});
  CHECK(draft.routine.variant_position == 2);
  CHECK(draft.is_dirty);

  routines::remove_entry(draft, EntryRef{-1, 2});  // the block itself is no entry
  CHECK(draft.routine.entries.size() == 5);
  routines::remove_entry(draft, EntryRef{-1, 0});
  CHECK(draft.routine.variant_position == 1);
  CHECK(f.name_of(draft.routine.entries[0].exercise_id) == "Shoulder press");
  routines::remove_entry(draft, EntryRef{-1, 2});  // behind the block: reverse raises
  CHECK(draft.routine.variant_position == 1);
  CHECK(f.names(draft.routine.entries) ==
        std::vector<std::string>{"Shoulder press", "Standing calf raises", "Biceps curls"});

  const size_t size = draft.routine.variants[0].size();
  routines::add_entry(draft, 0, curl);
  CHECK(draft.routine.variants[0].size() == size + 1);
  routines::remove_entry(draft, EntryRef{0, 0});
  CHECK(draft.routine.variants[0].size() == size);
  CHECK(draft.exercises.empty());
}

TEST_CASE("routine_draft_test.refs_that_name_nothing_change_nothing") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  for (const EntryRef ref : {EntryRef{-1, -1}, EntryRef{-1, 5}, EntryRef{2, 0}, EntryRef{-2, 0}, EntryRef{0, 99}}) {
    routines::remove_entry(draft, ref);
    routines::move_item(draft, ref, -1);
    routines::set_sets(draft, ref, 5);
  }
  routines::add_entry(draft, 7, f.find("Biceps curls"));
  routines::add_new_exercise(draft, 7, "Nothing", [&f] { return f.make_id(); });
  CHECK(draft.routine == f.routines[1]);
  CHECK(draft.exercises.empty());
  CHECK_FALSE(draft.is_dirty);
}

TEST_CASE("routine_draft_test.move_variant_block_as_one_item") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  routines::move_item(draft, EntryRef{-1, 2}, -1);
  CHECK(draft.routine.variant_position == 1);  // after Deadlifts
  CHECK(draft.routine.entries == f.routines[1].entries);
  CHECK(draft.is_dirty);

  routines::move_item(draft, EntryRef{-1, 0}, 1);  // Deadlifts past the block
  CHECK(draft.routine.variant_position == 0);
  CHECK(f.name_of(draft.routine.entries[0].exercise_id) == "Deadlifts");

  routines::move_item(draft, EntryRef{-1, 2}, -1);  // Shoulder press over Deadlifts
  CHECK(f.name_of(draft.routine.entries[0].exercise_id) == "Shoulder press");
  CHECK(draft.routine.variant_position == 0);
}

TEST_CASE("routine_draft_test.move_inside_a_variant") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  const auto before = f.names(draft.routine.variants[0]);
  routines::move_item(draft, EntryRef{0, 0}, 1);
  CHECK(f.names(draft.routine.variants[0]) == std::vector<std::string>{before[1], before[0], before[2]});
}

TEST_CASE("routine_draft_test.move_clamps_at_ends") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  routines::move_item(draft, EntryRef{-1, 0}, -1);
  routines::move_item(draft, EntryRef{-1, 4}, 1);
  routines::move_item(draft, EntryRef{0, 0}, -3);
  CHECK(draft.routine == f.routines[1]);
  CHECK_FALSE(draft.is_dirty);
  routines::move_item(draft, EntryRef{-1, 0}, 99);
  CHECK(f.name_of(draft.routine.entries.back().exercise_id) == "Deadlifts");
}

TEST_CASE("routine_draft_test.drop_takes_the_place_of_the_row_dropped_on") {
  Fixture f;
  RoutineDraft draft = f.open(1);  // Deadlifts, Shoulder press, the block, reverse raises, calf raises
  routines::drop_item(draft, EntryRef{-1, 0}, EntryRef{-1, 3});  // Deadlifts down past the block and the raises
  CHECK(f.name_of(draft.routine.entries[2].exercise_id) == "Deadlifts");
  CHECK(draft.routine.variant_position == 1);
  CHECK(draft.is_dirty);

  routines::drop_item(draft, EntryRef{-1, 3}, EntryRef{-1, 0});  // and back up to the top
  CHECK(draft.routine == f.routines[1]);
}

TEST_CASE("routine_draft_test.drop_moves_the_variant_block_and_rows_inside_a_variant") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  routines::drop_item(draft, EntryRef{-1, 2}, EntryRef{-1, 4});  // the block to the end
  CHECK(draft.routine.variant_position == 4);
  CHECK(draft.routine.entries == f.routines[1].entries);
  const auto before = f.names(draft.routine.variants[1]);
  routines::drop_item(draft, EntryRef{1, 2}, EntryRef{1, 0});
  CHECK(f.names(draft.routine.variants[1]) == std::vector<std::string>{before[2], before[0], before[1]});
}

TEST_CASE("routine_draft_test.drop_on_itself_or_into_another_list_changes_nothing") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  routines::drop_item(draft, EntryRef{-1, 1}, EntryRef{-1, 1});
  routines::drop_item(draft, EntryRef{-1, 1}, EntryRef{0, 0});
  routines::drop_item(draft, EntryRef{0, 0}, EntryRef{1, 2});
  routines::drop_item(draft, EntryRef{-1, 9}, EntryRef{-1, 0});
  routines::drop_item(draft, EntryRef{-1, 0}, EntryRef{-1, 9});
  CHECK(draft.routine == f.routines[1]);
  CHECK_FALSE(draft.is_dirty);
}

TEST_CASE("routine_draft_test.limits") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  const EntryRef ref{-1, 0};
  const auto& entry = draft.routine.entries[0];
  routines::set_sets(draft, ref, 10);
  routines::set_sets(draft, ref, entry.sets + 1);
  CHECK(entry.sets == 10);
  routines::set_sets(draft, ref, 0);
  CHECK(entry.sets == 1);
  routines::set_reps(draft, ref, 0);
  CHECK(entry.reps == 1);
  routines::set_reps(draft, ref, 101);
  CHECK(entry.reps == 100);
  routines::set_rest(draft, ref, 600);
  routines::set_rest(draft, ref, entry.rest_s + 15);
  CHECK(entry.rest_s == 600);
  routines::set_rest(draft, ref, -15);
  CHECK(entry.rest_s == 0);
  routines::set_rest(draft, ref, 100);
  CHECK(entry.rest_s == 105);  // the nearest step of 15
  routines::set_rest(draft, EntryRef{0, 0}, 45);
  CHECK(draft.routine.variants[0][0].rest_s == 45);
}

TEST_CASE("routine_draft_test.set_routine_type") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  routines::set_routine_type(draft, "full_body");
  CHECK_FALSE(draft.is_dirty);
  routines::set_routine_type(draft, "Grip day");
  CHECK(draft.routine.type == "Grip day");
  CHECK(draft.is_dirty);
}

TEST_CASE("routine_draft_test.empty_variant_is_dropped") {
  Fixture f;
  RoutineDraft draft = f.create("Arms");
  routines::add_variant(draft);
  CHECK(draft.routine.variant_position == 0);
  CHECK(draft.is_dirty);
  routines::add_entry(draft, -1, f.find("Biceps curls"));
  auto records = f.save(draft);
  REQUIRE(records.size() == 1);
  Routine saved = decode_routine_record(records[0]);
  CHECK(saved.variants.empty());
  CHECK(saved.variant_position == -1);
  CHECK(records[0].data.find("variant_block") == std::string::npos);

  routines::add_variant(draft);
  routines::add_entry(draft, 1, f.find("Skull crushers"));
  records = f.save(draft);
  saved = decode_routine_record(records[0]);
  REQUIRE(saved.variants.size() == 1);  // the empty first one is gone
  CHECK(f.names(saved.variants[0]) == std::vector<std::string>{"Skull crushers"});
  CHECK(saved.variant_position == 0);
}

TEST_CASE("routine_draft_test.records_decode") {
  Fixture f;
  f.routines[0].other_keys = R"({"x_extra":1})";
  RoutineDraft draft = f.open(0);
  routines::rename(draft, "Push day");
  const RecordId press = draft.routine.entries[1].exercise_id;
  std::ranges::find(f.exercises, press, &Exercise::id)->other_keys = R"({"x_extra":2})";
  routines::edit_exercise(draft, f.exercises, press, [](Exercise& exercise) {
    exercise.weight_g = 14000;
  });
  const auto records = f.save(draft);
  REQUIRE(records.size() == 2);

  CHECK(records[0].kind == RecordKind::exercise);
  CHECK(records[0].id == press);
  CHECK_FALSE(records[0].is_hidden);
  const auto exercise = exercises::decode_exercise(records[0]);
  REQUIRE(exercise.has_value());
  CHECK(exercise->weight_g == 14000);
  CHECK(exercise->other_keys == R"({"x_extra":2})");

  CHECK(records[1].kind == RecordKind::routine);
  CHECK(records[1].id == f.routines[0].id);
  CHECK(records[1].changed_at_ms == kNow.unix_ms);
  const Routine routine = decode_routine_record(records[1]);
  CHECK(routine.name == "Push day");
  CHECK(routine.note == "Squat + horizontal push/pull");
  CHECK(routine.other_keys == R"({"x_extra":1})");
  CHECK(routine.variant_position == 4);
  CHECK(routine.variants == f.routines[0].variants);
}

TEST_CASE("routine_draft_test.an_exercise_edited_back_is_not_written") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  const RecordId id = draft.routine.entries[0].exercise_id;
  routines::edit_exercise(draft, f.exercises, id, [](Exercise& exercise) { exercise.weight_g += 1000; });
  routines::edit_exercise(draft, f.exercises, id, [](Exercise& exercise) { exercise.weight_g -= 1000; });
  const auto records = f.save(draft);
  REQUIRE(records.size() == 1);
  CHECK(records[0].kind == RecordKind::routine);
}

TEST_CASE("routine_draft_test.new_exercise_is_saved_with_the_routine") {
  Fixture f;
  RoutineDraft draft = f.create("Arms");
  routines::add_new_exercise(draft, -1, "Hammer curls", [&f] { return f.make_id(); });
  CHECK(routines::can_save(draft));
  REQUIRE(draft.exercises.size() == 1);
  const Exercise& made = draft.exercises[0];
  CHECK(made.name == "Hammer curls");
  CHECK(made.short_name == "HAMME");
  CHECK(made.equipment == exercises::Equipment::dumbbell);
  CHECK(made.dumbbell_count == 2);
  CHECK(made.primary == MuscleGroup::chest);
  CHECK(made.weight_g == 8000);
  CHECK(made.picture.empty());

  const auto records = f.save(draft);  // one list, one append
  REQUIRE(records.size() == 2);
  CHECK(records[0].kind == RecordKind::exercise);
  CHECK(records[0].id == made.id);
  CHECK(exercises::decode_exercise(records[0]).has_value());
  const Routine routine = decode_routine_record(records[1]);
  REQUIRE(routine.entries.size() == 1);
  CHECK(routine.entries[0] == routines::RoutineEntry{made.id, 3, 10, 90});
}

TEST_CASE("routine_draft_test.secondary_never_holds_primary") {
  Fixture f;
  RoutineDraft draft = f.create("Arms");
  routines::add_new_exercise(draft, -1, "Dips", [&f] { return f.make_id(); });
  const RecordId id = draft.exercises[0].id;
  routines::edit_exercise(draft, f.exercises, id, [](Exercise& exercise) {
    exercise.secondary = {MuscleGroup::chest, MuscleGroup::triceps};
  });
  CHECK(draft.exercises[0].secondary == std::vector<MuscleGroup>{MuscleGroup::triceps});
  routines::edit_exercise(draft, f.exercises, id,
                          [](Exercise& exercise) { exercise.primary = MuscleGroup::triceps; });
  CHECK(draft.exercises[0].secondary.empty());
}

TEST_CASE("routine_draft_test.delete_routine_hides_it_and_drops_it_from_the_rotation") {
  Fixture f;
  f.rotation.other_keys = R"({"x_extra":1})";
  RoutineDraft draft = f.open(0);
  routines::delete_routine(draft);
  CHECK(draft.is_deleted);
  CHECK(draft.is_dirty);
  const auto records = f.save(draft);
  REQUIRE(records.size() == 2);
  CHECK(records[0].kind == RecordKind::routine);
  CHECK(records[0].is_hidden);
  CHECK(decode_routine_record(records[0]).note == "Squat + horizontal push/pull");
  CHECK(records[1].kind == RecordKind::rotation);
  CHECK_FALSE(records[1].is_hidden);
  CHECK(records[1].id == routines::make_seed_rotation().id);
  CHECK(records[1].id != RecordId{});
  const auto rotation = routines::decode_rotation(records[1]);
  REQUIRE(rotation.has_value());
  CHECK(rotation->routine_ids == std::vector<RecordId>{f.routines[1].id});
  CHECK(rotation->other_keys == R"({"x_extra":1})");
}

TEST_CASE("routine_draft_test.delete_routine_outside_the_rotation_or_never_saved") {
  Fixture f;
  f.rotation.routine_ids.erase(f.rotation.routine_ids.begin());
  RoutineDraft draft = f.open(0);
  routines::delete_routine(draft);
  CHECK(f.save(draft).size() == 1);

  RoutineDraft fresh = f.create("Arms");
  routines::delete_routine(fresh);
  CHECK(f.save(fresh).empty());
}

TEST_CASE("routine_draft_test.delete_exercise_hides_it") {
  Fixture f;
  RoutineDraft draft = f.open(1);
  const Exercise deadlifts = f.find("Deadlifts");
  routines::add_entry(draft, 0, deadlifts);
  routines::hide_exercise(draft, f.exercises, deadlifts.id);
  CHECK(f.name_of(draft.routine.entries[0].exercise_id) == "Shoulder press");
  CHECK(draft.routine.variant_position == 1);
  CHECK(draft.routine.variants == f.routines[1].variants);

  const auto records = f.save(draft);
  REQUIRE(records.size() == 2);
  CHECK(records[0].kind == RecordKind::exercise);
  CHECK(records[0].id == deadlifts.id);
  CHECK(records[0].is_hidden);
  for (const auto& record : records) CHECK(record.kind != RecordKind::set);

  RoutineDraft fresh = f.create("Arms");  // one that was never saved leaves no record
  routines::add_new_exercise(fresh, -1, "Dips", [&f] { return f.make_id(); });
  routines::hide_exercise(fresh, f.exercises, fresh.exercises[0].id);
  CHECK(fresh.exercises.empty());
  CHECK(fresh.routine.entries.empty());
}

TEST_CASE("routine_draft_test.can_save") {
  Fixture f;
  RoutineDraft draft = f.create("Arms");
  CHECK_FALSE(routines::can_save(draft));
  routines::set_routine_type(draft, "upper");
  CHECK_FALSE(routines::can_save(draft));  // no entry
  routines::add_variant(draft);
  CHECK_FALSE(routines::can_save(draft));
  routines::add_entry(draft, 0, f.find("Biceps curls"));
  CHECK(routines::can_save(draft));  // one entry, in a variant
  draft.routine.name.clear();
  CHECK_FALSE(routines::can_save(draft));
}

TEST_CASE("routine_draft_test.delete_exercise_that_was_the_only_entry_can_be_saved") {
  Fixture f;
  const Exercise curl = f.find("Biceps curls");
  Routine one = f.routines[0];
  one.entries = {{.exercise_id = curl.id}};
  one.variants.clear();
  one.variant_position = -1;
  f.routines = {one};
  RoutineDraft draft = f.open(0);
  routines::hide_exercise(draft, f.exercises, curl.id);
  CHECK(draft.routine.entries.empty());
  CHECK(routines::can_save(draft));

  const auto records = f.save(draft);
  REQUIRE(records.size() == 2);
  CHECK(records[0].kind == RecordKind::exercise);
  CHECK(records[0].id == curl.id);
  CHECK(records[0].is_hidden);
  CHECK(exercises::decode_exercise(records[0]).has_value());
  CHECK(records[1].kind == RecordKind::routine);
  CHECK(records[1].id == one.id);
  CHECK_FALSE(records[1].is_hidden);
  const Routine saved = decode_routine_record(records[1]);
  CHECK(saved.name == one.name);
  CHECK(saved.note == one.note);
  CHECK(saved.entries.empty());
  CHECK(saved.variant_position == -1);

  draft.routine.name.clear();  // a name is still needed
  CHECK_FALSE(routines::can_save(draft));
}

TEST_CASE("routine_draft_test.a_new_exercise_taken_out_of_the_routine_is_still_saved") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  routines::add_new_exercise(draft, -1, "Dips", [&f] { return f.make_id(); });
  routines::remove_entry(draft, EntryRef{-1, 5});  // REMOVE FROM keeps the exercise
  CHECK(draft.routine == f.routines[0]);
  const auto records = f.save(draft);
  REQUIRE(records.size() == 2);
  CHECK(records[0].kind == RecordKind::exercise);
  CHECK_FALSE(records[0].is_hidden);
}

TEST_CASE("routine_draft_test.find_draft_exercise") {
  Fixture f;
  RoutineDraft draft = f.open(0);
  const RecordId id = draft.routine.entries[0].exercise_id;
  CHECK(routines::find_draft_exercise(draft, f.exercises, id) == &*std::ranges::find(f.exercises, id, &Exercise::id));
  routines::edit_exercise(draft, f.exercises, id, [](Exercise& exercise) { exercise.weight_g = 14000; });
  CHECK(routines::find_draft_exercise(draft, f.exercises, id) == &draft.exercises[0]);
  routines::add_new_exercise(draft, -1, "Dips", [&f] { return f.make_id(); });
  CHECK(routines::find_draft_exercise(draft, f.exercises, draft.exercises[1].id) == &draft.exercises[1]);
  CHECK(routines::find_draft_exercise(draft, f.exercises, RecordId{}) == nullptr);
}
