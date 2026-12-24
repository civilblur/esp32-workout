#include "exercises/ui/muscle_icon.h"

#include <memory>

#include "ui_kit/widgets.h"

namespace exercises {

lv_obj_t* make_muscle_icon(lv_obj_t* parent, std::span<const MuscleGroup> primary,
                           std::span<const MuscleGroup> secondary, BodyView view, int32_t figure_px) {
  auto owned = std::make_unique<MuscleDrawing>(make_muscle_drawing(
      primary, secondary, view, ui_kit::get_appearance() == ui_kit::Appearance::light));
  lv_obj_t* icon = ui_kit::make_vector_drawing(parent, owned->get(), figure_px);
  lv_obj_add_event_cb(
      icon, [](lv_event_t* event) { delete static_cast<MuscleDrawing*>(lv_event_get_user_data(event)); },
      LV_EVENT_DELETE, owned.release());
  return icon;
}

}  // namespace exercises
