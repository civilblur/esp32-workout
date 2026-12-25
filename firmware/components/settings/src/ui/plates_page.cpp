// open_plates_page, open_add_plate_layer: see settings/ui/equipment_pages.h.
#include "equipment_parts.h"
#include "ui_kit/icons.h"

namespace settings::ui {

EquipmentPage open_plates_page(const EquipmentView& view) {
  EquipmentPage page = parts::make_equipment_page(view);
  if (!view.rows.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(page.column);
    for (const EquipmentRow& row : view.rows) parts::add_stepper_row(page, list, row);
  }
  ui_kit::make_button(page.column, {view.action, {}}, ui_kit::ButtonStyle::plain, view.on_action, ui_kit::kIconAdd);
  lv_screen_load(page.screen);
  return page;
}

AddPlateLayer open_add_plate_layer(lv_obj_t* screen, const AddPlateView& view) {
  AddPlateLayer made{.layer = ui_kit::open_layer(screen, view.title, {})};
  lv_obj_set_flex_align(made.layer.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  made.stepper = ui_kit::make_stepper(made.layer.body, {.value = view.weight,
                                                        .unit = {},
                                                        .can_less = view.can_less,
                                                        .can_more = view.can_more,
                                                        .on_less = view.on_less,
                                                        .on_more = view.on_more,
                                                        .is_wide = true});
  ui_kit::make_button(made.layer.body, {view.add, {}}, ui_kit::ButtonStyle::filled, view.on_add);
  return made;
}

}  // namespace settings::ui
