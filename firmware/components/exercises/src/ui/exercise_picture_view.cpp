#include <array>

#include "exercises/model/exercise_picture.h"
#include "exercises/ui/muscle_icon.h"
#include "ui_kit/widgets.h"

namespace exercises {

lv_obj_t* make_exercise_picture(lv_obj_t* parent, const Exercise& exercise, int32_t size_px) {
  if (const auto picture = get_exercise_picture(exercise.picture)) {
    return ui_kit::make_vector_drawing(parent, *picture, size_px);
  }
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(box, size_px, size_px);
  ui_kit::set_layout_key(box, "muscle_picture");
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  // Two figures and their gap are 77 units wide, a figure 36 (muscle_map.h).
  const std::array<MuscleGroup, 1> primary{exercise.primary};
  make_muscle_icon(box, primary, exercise.secondary, BodyView::both, size_px * 36 / 77);
  return box;
}

}  // namespace exercises
