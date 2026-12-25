#pragma once
// The Weight plates, Handles and Handle pages and the ADD PLATE layer, built from their views (equipment_view.h).
#include <string_view>
#include <vector>

#include "lvgl.h"
#include "settings/ui/equipment_view.h"
#include "ui_kit/widgets.h"

namespace settings::ui {

// A page on show: what update_equipment_page changes. Its objects go with the screen.
struct EquipmentPage {
  lv_obj_t* screen = nullptr;  // its first child is the status bar
  lv_obj_t* column = nullptr;  // scrolls
  lv_obj_t* save_group = nullptr;  // nullptr on a page that saves nothing
  lv_obj_t* notice = nullptr;      // the refused save's line
  std::vector<lv_obj_t*> steppers = {};  // the stepper rows', in the view's order
};

// Each builds its page and loads it.
EquipmentPage open_plates_page(const EquipmentView& view);
EquipmentPage open_handles_page(const EquipmentView& view);
EquipmentPage open_handle_page(const EquipmentView& view);

// The steppers, the SAVE group and the notice, in place: the view has the rows the page was built with.
void update_equipment_page(const EquipmentPage& page, const EquipmentView& view);

struct AddPlateLayer {
  ui_kit::Layer layer = {};
  lv_obj_t* stepper = nullptr;
};
AddPlateLayer open_add_plate_layer(lv_obj_t* screen, const AddPlateView& view);

}  // namespace settings::ui
