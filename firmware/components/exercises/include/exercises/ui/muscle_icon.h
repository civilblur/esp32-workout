#pragma once
// The muscle icon and the exercise picture as widgets.
#include <span>

#include "exercises/model/exercise.h"
#include "exercises/model/muscle_map.h"
#include "lvgl.h"

namespace exercises {

// The body map, each figure figure_px square (BodyView::both: two, side by side), in the appearance of now.
lv_obj_t* make_muscle_icon(lv_obj_t* parent, std::span<const MuscleGroup> primary,
                           std::span<const MuscleGroup> secondary, BodyView view, int32_t figure_px);

// The exercise's built-in picture, size_px square; when it has none, its muscle icon (front and back) centred in that
// square (E16).
lv_obj_t* make_exercise_picture(lv_obj_t* parent, const Exercise& exercise, int32_t size_px);

}  // namespace exercises
