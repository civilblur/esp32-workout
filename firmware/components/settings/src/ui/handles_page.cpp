// open_handles_page: see settings/ui/equipment_pages.h.
#include "equipment_parts.h"
#include "ui_kit/icons.h"

namespace settings::ui {

EquipmentPage open_handles_page(const EquipmentView& view) {
  const EquipmentPage page = parts::make_equipment_page(view);
  if (!view.rows.empty()) {
    lv_obj_t* list = ui_kit::make_grouped_list(page.column);
    for (const EquipmentRow& row : view.rows) {
      lv_obj_t* item = ui_kit::add_list_row(list, {row.label, {}}, {}, true, row.on_tap);
      ui_kit::set_row_title_sl_text(item);  // the handle's name is the owner's text
      lv_obj_t* value = ui_kit::add_row_value(item);
      if (!row.tag.empty()) ui_kit::text(value, ui_kit::Role::label, row.tag, ui_kit::Tone::accent);
      lv_obj_t* words = ui_kit::text(value, ui_kit::Role::body, row.value, ui_kit::Tone::quiet);
      if (!row.tag.empty()) ui_kit::set_gap_before(words, ui_kit::Gap::in_line);
    }
  }
  ui_kit::make_button(page.column, {view.action, {}}, ui_kit::ButtonStyle::plain, view.on_action, ui_kit::kIconAdd);
  lv_screen_load(page.screen);
  return page;
}

}  // namespace settings::ui
