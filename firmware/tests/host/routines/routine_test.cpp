#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "exercises/model/seed_exercises.h"
#include "record_test_support.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"

using routines::Routine;
using test_support::read_fixture;
using test_support::with_data;

namespace {

Routine decode(const std::string& data) {
  const auto routine = routines::decode_routine(with_data(read_fixture("routine"), data));
  REQUIRE(routine.has_value());
  return *routine;
}

std::string name_of(const journal::RecordId& id) {
  for (const auto& exercise : exercises::make_seed_exercises()) {
    if (exercise.id == id) return exercise.name;
  }
  return "?";
}

constexpr const char* kItem = R"({"exercise_id":"5c016a58ce1d999617508ed35b900bf6","sets":3,"reps":10,"rest_s":90})";

}  // namespace

TEST_CASE("routine.round_trips_fixture_and_seeds") {
  test_support::check_round_trip(journal::RecordKind::routine, routines::decode_routine, routines::encode_routine_data);
  test_support::check_round_trip(journal::RecordKind::rotation, routines::decode_rotation,
                                 routines::encode_rotation_data);
}

TEST_CASE("routine.fixture_fields") {
  const auto routine = routines::decode_routine(read_fixture("routine"));
  REQUIRE(routine.has_value());
  CHECK(routine->id.to_hex() == "1a09f4c29bea4781fd72169b600ea0cd");
  CHECK(routine->name == "Routine A");
  CHECK(routine->short_name == "A");
  CHECK(routine->type == "strength");
  REQUIRE(routine->entries.size() == 1);
  CHECK(routine->entries[0].exercise_id.to_hex() == "5c016a58ce1d999617508ed35b900bf6");
  CHECK(routine->entries[0].sets == 3);
  CHECK(routine->entries[0].reps == 10);
  CHECK(routine->entries[0].rest_s == 90);
  CHECK(routine->variant_position == 1);
  REQUIRE(routine->variants.size() == 1);
  CHECK(routine->variants[0][0].reps == 8);
}

TEST_CASE("routine.variant_block") {
  const std::string item = kItem;
  SUBCASE("a block without variants is dropped") {
    CHECK(decode(R"({"items":[{"variant_block":true},)" + item + "]}").variant_position == -1);
  }
  SUBCASE("variants without a block put it at the end") {
    CHECK(decode(R"({"items":[)" + item + R"(],"variants":[[)" + item + "]]}").variant_position == 1);
  }
  SUBCASE("a second block is ignored") {
    const Routine routine = decode(R"({"items":[{"variant_block":true},)" + item +
                                   R"(,{"variant_block":true}],"variants":[[)" + item + "]]}");
    CHECK(routine.variant_position == 0);
    CHECK(routine.entries.size() == 1);
  }
  SUBCASE("the block goes back where it was") {
    const Routine routine =
        decode(R"({"items":[)" + item + R"(,{"variant_block":true},)" + item + R"(],"variants":[[)" + item + "]]}");
    CHECK(routine.variant_position == 1);
    CHECK(routines::encode_routine_data(routine).find(R"("items":[)" + item + R"(,{"variant_block":true},)" + item +
                                                      "]") != std::string::npos);
  }
}

TEST_CASE("routine.seeds") {
  const auto seeds = routines::make_seed_routines();
  REQUIRE(seeds.size() == 2);
  const Routine& a = seeds[0];
  const Routine& b = seeds[1];
  CHECK(a.name == "Routine A");
  CHECK(a.type == "full_body");
  CHECK(a.note == "Squat + horizontal push/pull");
  CHECK(a.variant_position == 4);
  CHECK(b.variant_position == 2);

  std::vector<std::string> names;
  std::vector<bool> from_variant;
  for (const auto& item : routines::get_session_items(b, 0)) {
    names.push_back(name_of(item.entry.exercise_id));
    from_variant.push_back(item.is_variant);
  }
  CHECK(names == std::vector<std::string>{"Deadlifts", "Shoulder press", "Skull crushers", "Biceps curls",
                                          "Russian twists", "Dumbbell reverse raises", "Standing calf raises"});
  CHECK(from_variant == std::vector<bool>{false, false, true, true, true, false, false});

  CHECK(routines::get_variant_tag(b, 1) == "B2");
  CHECK(routines::get_variant_tag(b, -1).empty());

  const auto main_only = routines::get_session_items(a, -1);
  CHECK(main_only.size() == 4);
  for (const auto& item : main_only) CHECK_FALSE(item.is_variant);
  CHECK(routines::get_session_items(a, 2).size() == 4);  // no such variant
  CHECK(routines::get_session_items(a, 1).size() == 7);

  const auto rotation = routines::make_seed_rotation();
  CHECK(rotation.routine_ids == std::vector<journal::RecordId>{a.id, b.id});
}
