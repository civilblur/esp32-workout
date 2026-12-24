// open_handle_page: see settings/ui/equipment_pages.h.
#include <vector>

#include "equipment_parts.h"

namespace settings::ui {
namespace {

// A setting's name in body, not a list row's item title (DESIGN-LANGUAGE "Settings rows").
void use_body_label(lv_obj_t* item, const std::string& label) {
  lv_obj_t* name = ui_kit::text(ui_kit::replace_row_title(item), ui_kit::Role::body, label);
  lv_obj_set_width(name, LV_PCT(100));
}

void add_link_row(lv_obj_t* list, const EquipmentRow& row) {
  lv_obj_t* item = ui_kit::add_list_row(list, {row.label, {}}, row.value, true, row.on_tap);
  // The value is the handle's name, the owner's text: it may end in "…".
  if (!row.value.empty()) lv_obj_add_flag(lv_obj_get_child(item, 1), ui_kit::kSlTextFlag);
  use_body_label(item, row.label);
  parts::use_whole_row(item);
}

void add_segmented_row(lv_obj_t* list, const EquipmentRow& row) {
  lv_obj_t* item = ui_kit::add_list_row(list, {row.label, {}}, {}, false, {});
  use_body_label(item, row.label);
  lv_obj_t* value = ui_kit::add_row_value(item);
  lv_obj_set_height(value, ui_kit::size(ui_kit::Size::touch));  // the segments are touched over it
  std::vector<ui_kit::BilingualText> options;
  for (const std::string& option : row.options) options.push_back({option, {}});
  ui_kit::make_segmented(value, options, row.selected, row.on_select, {}, true);
  parts::use_whole_row(item);
}

}  // namespace

EquipmentPage open_handle_page(const EquipmentView& view) {
  EquipmentPage page = parts::make_equipment_page(view);
  lv_obj_t* list = ui_kit::make_grouped_list(page.column);
  for (const EquipmentRow& row : view.rows) {
    switch (row.kind) {
      case EquipmentRowKind::stepper:
        use_body_label(parts::add_stepper_row(page, list, row), row.label);
        break;
      case EquipmentRowKind::link:
        add_link_row(list, row);
        break;
      case EquipmentRowKind::segmented:
        add_segmented_row(list, row);
        break;
    }
  }
  if (!view.action.empty()) {
    ui_kit::make_button(page.column, {view.action, {}}, ui_kit::ButtonStyle::quiet, view.on_action);
  }
  lv_screen_load(page.screen);
  return page;
}

}  // namespace settings::ui
