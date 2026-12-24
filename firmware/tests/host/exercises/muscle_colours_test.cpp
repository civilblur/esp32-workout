#include <doctest/doctest.h>
#include "exercises/model/muscle_colours.h"

using exercises::get_group_rgb;
using exercises::MuscleGroup;

TEST_CASE("muscle_colours.front_groups_take_step_1") {
  CHECK(get_group_rgb(MuscleGroup::chest, false) == 0xFF6F1F);
  CHECK(get_group_rgb(MuscleGroup::shoulders, false) == 0x3D9BFF);
  CHECK(get_group_rgb(MuscleGroup::core, false) == 0xA58CFF);
  CHECK(get_group_rgb(MuscleGroup::forearms, false) == 0xFFBF1A);
  CHECK(get_group_rgb(MuscleGroup::biceps, false) == 0xFF4D9A);
  CHECK(get_group_rgb(MuscleGroup::quads, false) == 0x26D158);
  CHECK(get_group_rgb(MuscleGroup::shoulders, true) == 0x0066E6);
  CHECK(get_group_rgb(MuscleGroup::chest, true) == 0xE85500);
}

TEST_CASE("muscle_colours.back_groups_are_the_hue_30_percent_toward_the_text_colour") {
  // As the mockup's mix(): each channel Math.round(a + (b - a) * 0.3).
  CHECK(get_group_rgb(MuscleGroup::back, false) == 0xFB9760);    // 0xFF6F1F toward 0xF2F5F7
  CHECK(get_group_rgb(MuscleGroup::traps, false) == 0x73B6FD);   // 0x3D9BFF toward 0xF2F5F7
  CHECK(get_group_rgb(MuscleGroup::back, true) == 0xA53F03);     // 0xE85500 toward 0x0A0A0A
  CHECK(get_group_rgb(MuscleGroup::glutes, true) == 0x4323A4);   // 0x5B2EE6 toward 0x0A0A0A
  CHECK(exercises::mix_rgb(0x000000, 0xFFFFFF, 0.5) == 0x808080);
}
