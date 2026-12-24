#include <string_view>

#include <doctest/doctest.h>
#include "exercises/model/exercise_picture.h"
#include "exercises/model/seed_exercises.h"

using ui_kit::Ink;

namespace {

constexpr std::string_view kKeys[] = {
    "deadlifts",   "shoulder-press", "biceps-curls",  "decline-fly",    "front-squats",
    "bench-press", "bent-over-rows", "calf-raises",   "lateral-raises", "sit-ups",
    "shrugs",      "russian-twists", "decline-press", "reverse-raises", "skull-crushers"};

}  // namespace

TEST_CASE("exercise_picture.every_key_has_a_drawing_within_its_view") {
  for (const std::string_view key : kKeys) {
    CAPTURE(key);
    const auto picture = exercises::get_exercise_picture(key);
    REQUIRE(picture.has_value());
    CHECK(picture->view_units == 120);
    CHECK_FALSE(picture->shapes.empty());
    for (const ui_kit::VectorPoint& point : picture->points) {
      REQUIRE(point.x10 >= 0);
      REQUIRE(point.x10 <= 1200);
      REQUIRE(point.y10 >= 0);
      REQUIRE(point.y10 <= 1200);
    }
    for (const ui_kit::VectorShape& shape : picture->shapes) {
      REQUIRE(shape.point_count >= 2);
      REQUIRE(shape.first_point + shape.point_count <= picture->points.size());
      REQUIRE(shape.first_triangle + shape.triangle_count <= picture->triangles.size());
      CHECK((shape.fill == Ink::none) == (shape.triangle_count == 0));
      CHECK((shape.fill != Ink::none || shape.stroke != Ink::none));
      for (size_t i = 0; i < shape.triangle_count; ++i) {
        for (const uint16_t corner : picture->triangles[shape.first_triangle + i]) REQUIRE(corner < shape.point_count);
      }
    }
  }
}

TEST_CASE("exercise_picture.the_start_pose_is_dashed_the_end_pose_accent_the_weight_a_target") {
  const auto picture = exercises::get_exercise_picture("deadlifts");
  REQUIRE(picture.has_value());
  bool has_ghost = false, has_limbs = false, has_dots = false, has_target = false, has_tapered_torso = false;
  for (const ui_kit::VectorShape& shape : picture->shapes) {
    has_ghost |= shape.stroke == Ink::ghost && shape.dash_on10 == 30 && shape.dash_off10 == 20;
    has_limbs |= shape.stroke == Ink::accent && shape.width10 == 25 && !shape.is_closed;
    has_dots |= shape.stroke == Ink::accent && shape.dash_on10 == 10 && shape.dash_off10 == 30 && shape.is_round_cap;
    has_target |= shape.fill == Ink::background && shape.stroke == Ink::text && shape.width10 == 20;
    has_tapered_torso |= shape.fill == Ink::accent_fill && shape.stroke == Ink::accent && shape.point_count == 4;
  }
  CHECK(has_ghost);
  CHECK(has_limbs);
  CHECK(has_dots);
  CHECK(has_target);
  CHECK(has_tapered_torso);
}

TEST_CASE("exercise_picture.unknown_key_has_none") {
  CHECK_FALSE(exercises::get_exercise_picture("unknown").has_value());
  CHECK_FALSE(exercises::get_exercise_picture("").has_value());
}

TEST_CASE("exercise_picture.every_seed_picture_exists") {
  for (const exercises::Exercise& exercise : exercises::make_seed_exercises()) {
    if (exercise.picture.empty()) continue;
    CAPTURE(exercise.picture);
    CHECK(exercises::get_exercise_picture(exercise.picture).has_value());
  }
}
