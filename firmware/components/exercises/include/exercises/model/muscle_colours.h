#pragma once
// The muscle group colours (DESIGN-LANGUAGE "Muscle group colours"), as 0xRRGGBB.
#include <cstdint>

#include "exercises/model/muscle_group.h"

namespace exercises {

// `from` mixed toward `to` by t (0..1), each channel rounded to the nearest, as the mockups' mix().
uint32_t mix_rgb(uint32_t from, uint32_t to, double t);

// A front-view group takes its hue's step 1, its back-view partner step 2 (30 % toward the text colour).
uint32_t get_group_rgb(MuscleGroup group, bool is_light);

}  // namespace exercises
