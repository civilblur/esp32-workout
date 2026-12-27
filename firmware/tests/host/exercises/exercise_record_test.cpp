#include "exercises/model/exercise_record.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "exercises/model/seed_exercises.h"
#include "record_test_support.h"

using exercises::Equipment;
using exercises::Exercise;
using exercises::MuscleGroup;
using test_support::read_fixture;
using test_support::with_data;

TEST_CASE("exercise_record.round_trips_fixture_and_seeds") {
  test_support::check_round_trip(journal::RecordKind::exercise, exercises::decode_exercise,
                                 exercises::encode_exercise_data);
}

TEST_CASE("exercise_record.fixture_fields") {
  const auto exercise = exercises::decode_exercise(read_fixture("exercise"));
  REQUIRE(exercise.has_value());
  CHECK(exercise->id.to_hex() == "5c016a58ce1d999617508ed35b900bf6");
  CHECK(exercise->name == "Dumbbell shoulder press");
  CHECK(exercise->short_name == "Press");
  CHECK(exercise->primary == MuscleGroup::shoulders);
  CHECK(exercise->secondary == std::vector<MuscleGroup>{MuscleGroup::triceps, MuscleGroup::chest});
  CHECK(exercise->equipment == Equipment::dumbbell);
  CHECK(exercise->dumbbell_count == 2);
  CHECK(exercise->weight_g == 12000);
  CHECK(exercise->sets == 3);
  CHECK(exercise->reps == 10);
  CHECK(exercise->rest_s == 90);
  CHECK(exercise->picture == "shoulder_press");
  CHECK(exercise->how == "1. Sit tall, dumbbells at shoulder height.\n2. Press straight up.\n3. Lower in 2 s.");
  CHECK_FALSE(exercise->handle_id.has_value());
  CHECK_FALSE(exercise->is_hidden);
}

TEST_CASE("exercise_record.defaults_and_the_keys_written") {
  auto record = with_data(read_fixture("exercise"), R"({"name":"Push-ups","primary":"chest","equipment":"bodyweight"})");
  record.is_hidden = true;
  const auto exercise = exercises::decode_exercise(record);
  REQUIRE(exercise.has_value());
  CHECK(exercise->is_hidden);
  CHECK(exercise->secondary.empty());
  CHECK(exercise->dumbbell_count == 1);
  CHECK(exercise->sets == 3);
  CHECK(exercise->reps == 10);
  CHECK(exercise->rest_s == 90);
  CHECK(exercise->weight_g == 0);
  CHECK(exercise->how.empty());  // a record from before the how-to
  CHECK(exercises::encode_exercise_data(*exercise) ==
        R"({"name":"Push-ups","short":null,"primary":"chest","secondary":[],"equipment":"bodyweight","dumbbells":1,)"
        R"("weight_g":0,"sets":3,"reps":10,"rest_s":90,"note":"","how":"","picture":null,"handle_id":null})");
}

TEST_CASE("exercise_record.a_dumbbell_count_that_is_no_positive_integer_takes_the_default") {
  for (const char* count : {"0", "-1", "1.5", "\"2\"", "null"}) {
    const auto exercise = exercises::decode_exercise(with_data(
        read_fixture("exercise"),
        std::string(R"({"name":"x","primary":"chest","equipment":"dumbbell","dumbbells":)") + count + "}"));
    REQUIRE(exercise.has_value());
    CHECK(exercise->dumbbell_count == 2);
  }
}

// A synced record may hold any number: the dumbbell view's sums divide by it (security review). Past the most it takes
// the default, as a count that is no positive integer does (never a real 10).
TEST_CASE("exercise_record.a_dumbbell_count_past_the_most_takes_the_default") {
  const auto huge = exercises::decode_exercise(with_data(
      read_fixture("exercise"), R"({"name":"x","primary":"chest","equipment":"dumbbell","dumbbells":2000000000})"));
  REQUIRE(huge.has_value());
  CHECK(huge->dumbbell_count == 2);
  const auto most = exercises::decode_exercise(with_data(
      read_fixture("exercise"), R"({"name":"x","primary":"chest","equipment":"dumbbell","dumbbells":10})"));
  REQUIRE(most.has_value());
  CHECK(most->dumbbell_count == exercises::kMaxDumbbellCount);
}

TEST_CASE("exercise_record.handle_id") {
  auto exercise = exercises::decode_exercise(read_fixture("exercise"));
  REQUIRE(exercise.has_value());
  exercise->handle_id = journal::RecordId::parse_hex("fa55a31ece0774cfa4bb0b35f2e83728");
  const auto data = exercises::encode_exercise_data(*exercise);
  CHECK(data.find(R"("handle_id":"fa55a31ece0774cfa4bb0b35f2e83728")") != std::string::npos);
  const auto again = exercises::decode_exercise(with_data(read_fixture("exercise"), data));
  REQUIRE(again.has_value());
  CHECK(again->handle_id == exercise->handle_id);
}

TEST_CASE("exercise_record.a_required_field_missing_or_wrong_is_invalid") {
  for (const char* data : {
           R"({"primary":"chest","equipment":"barbell"})",
           R"({"name":1,"primary":"chest","equipment":"barbell"})",
           R"({"name":"x","equipment":"barbell"})",
           R"({"name":"x","primary":"abs","equipment":"barbell"})",
           R"({"name":"x","primary":"chest"})",
           R"({"name":"x","primary":"chest","equipment":"cable"})",
           R"({"name":"x","primary":"chest","equipment":"barbell","secondary":"back"})",
           R"({"name":"x","primary":"chest","equipment":"barbell","secondary":["abs"]})",
           "[]", "not json"}) {
    CAPTURE(data);
    const auto exercise = exercises::decode_exercise(with_data(read_fixture("exercise"), data));
    REQUIRE_FALSE(exercise.has_value());
    CHECK(exercise.error() == shared::Error::protocol_invalid);
  }
  CHECK_FALSE(exercises::decode_exercise(read_fixture("set")).has_value());  // another kind's record
}

TEST_CASE("exercise_record.how_to_round_trips_and_a_wrong_one_reads_as_none") {
  auto exercise = exercises::decode_exercise(read_fixture("exercise"));
  REQUIRE(exercise.has_value());
  exercise->how = "1. Up.\n2. Down, \"slowly\".";
  const auto data = exercises::encode_exercise_data(*exercise);
  CHECK(data.find(R"("how":"1. Up.\n2. Down, \"slowly\".")") != std::string::npos);
  const auto again = exercises::decode_exercise(with_data(read_fixture("exercise"), data));
  REQUIRE(again.has_value());
  CHECK(again->how == exercise->how);
  for (const char* how : {"null", "7", "[\"1. Up\"]"}) {
    CAPTURE(how);
    const auto wrong = exercises::decode_exercise(with_data(
        read_fixture("exercise"), std::string(R"({"name":"x","primary":"chest","equipment":"barbell","how":)") + how + "}"));
    REQUIRE(wrong.has_value());  // still a readable exercise
    CHECK(wrong->how.empty());
  }
}

TEST_CASE("exercise_record.seeds") {
  const auto seeds = exercises::make_seed_exercises();
  REQUIRE(seeds.size() == 15);
  CHECK(seeds.front().name == "Front squats");
  CHECK(seeds.front().equipment == Equipment::barbell);
  CHECK(seeds.front().short_name.empty());
  CHECK(seeds.front().picture == "front-squats");
  for (const Exercise& seed : seeds) {
    CAPTURE(seed.name);
    CHECK(seed.how.starts_with("1. "));  // every seeded exercise says how to do it
    CHECK(seed.how.size() <= 600);
    CHECK(seed.note.empty());  // the owner's note stays theirs
    // ASCII only (and line breaks), so the board's fonts draw every character of it.
    CHECK(std::ranges::all_of(seed.how, [](char byte) { return byte == '\n' || (byte >= ' ' && byte <= '~'); }));
  }
}

TEST_CASE("exercise_record.split_steps_keeps_the_numbers_as_written") {
  using exercises::HowToStep;
  CHECK(exercises::split_steps("").empty());
  CHECK(exercises::split_steps("1. Up.\r\n\n  2)  Down. \nBreathe out.\n10. Again.\n3.No space\n123. Too long") ==
        std::vector<HowToStep>{{"1.", "Up."},
                               {"2)", "Down."},
                               {"", "Breathe out."},
                               {"10.", "Again."},
                               {"", "3.No space"},
                               {"", "123. Too long"}});
  CHECK(exercises::split_steps("4. ") == std::vector<HowToStep>{{"", "4."}});
}

TEST_CASE("exercise_record.count_steps_counts_the_lines_with_words") {
  CHECK(exercises::count_steps("") == 0);
  CHECK(exercises::count_steps("  \n\n") == 0);
  CHECK(exercises::count_steps("1. Up.") == 1);
  CHECK(exercises::count_steps("1. Up.\n2. Down.\n") == 2);
  CHECK(exercises::count_steps("1. Up.\r\n\r\n2. Down.\n  3. Again.") == 3);
  CHECK(exercises::count_steps(exercises::make_seed_exercises().front().how) == 5);
}

TEST_CASE("exercise_record.short_name") {
  CHECK(exercises::make_short_name("Shoulder press") == "SHOUL");
  CHECK(exercises::make_short_name("Sit-ups") == "SIT-U");
  CHECK(exercises::make_short_name("  Dip") == "DIP");
  CHECK(exercises::make_short_name("Ab wheel") == "AB");
  CHECK(exercises::make_short_name("Ärmhävningar") == "ÄRMHÄ");  // five letters, not five bytes
  CHECK(exercises::make_short_name("").empty());
}

TEST_CASE("exercise_record.default_dumbbell_count") {
  CHECK(exercises::get_default_dumbbell_count(Equipment::dumbbell) == 2);
  CHECK(exercises::get_default_dumbbell_count(Equipment::barbell) == 1);
  CHECK(exercises::get_default_dumbbell_count(Equipment::bodyweight) == 1);
  CHECK(exercises::get_default_dumbbell_count(Equipment::machine) == 1);
}

TEST_CASE("exercise_record.a_failed_allocation_gives_an_empty_encode") {
  auto exercise = exercises::decode_exercise(read_fixture("exercise"));
  REQUIRE(exercise.has_value());
  test_support::check_no_partial_encode([&] { return exercises::encode_exercise_data(*exercise); });
}
