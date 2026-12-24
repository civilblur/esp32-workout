// make_equipment_page, add_stepper_row (equipment_parts.h) and update_equipment_page.
#include "equipment_parts.h"
#include "ui_kit/layout_tags.h"

namespace settings::ui {
namespace {

void show_notice(lv_obj_t* notice, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(notice, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(notice, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace

namespace parts {

void use_whole_row(lv_obj_t* item) { ui_kit::tags::tag(item, ui_kit::tags::get_tag(item)->kind).is_whole = true; }

EquipmentPage make_equipment_page(const EquipmentView& view) {
  const ui_kit::Page made = ui_kit::make_page({view.title, {}}, view.on_back, {view.back, {}});
  EquipmentPage page{.screen = made.screen, .column = made.column};
  if (!view.save.empty()) {
    page.save_group = ui_kit::make_save_group(made.header, view.unsaved, view.save, view.on_save);
    ui_kit::update_save_group(page.save_group, view.is_dirty);
  }
  page.notice = ui_kit::paragraph(page.column, ui_kit::Role::body, view.failed, ui_kit::Tone::warn);
  show_notice(page.notice, view.has_failed);
  return page;
}

lv_obj_t* add_stepper_row(EquipmentPage& page, lv_obj_t* list, const EquipmentRow& row) {
  lv_obj_t* item = ui_kit::add_list_row(list, {row.label, {}}, {}, false, {});
  page.steppers.push_back(ui_kit::make_stepper(ui_kit::add_row_value(item), {.value = row.value,
                                                                             .unit = {},
                                                                             .can_less = row.can_less,
                                                                             .can_more = row.can_more,
                                                                             .on_less = row.on_less,
                                                                             .on_more = row.on_more,
                                                                             .is_wide = true,
                                                                             .value_role = ui_kit::Role::body}));
  use_whole_row(item);
  return item;
}

}  // namespace parts

void update_equipment_page(const EquipmentPage& page, const EquipmentView& view) {
  size_t stepper = 0;
  for (const EquipmentRow& row : view.rows) {
    if (row.kind != EquipmentRowKind::stepper || stepper >= page.steppers.size()) continue;
    ui_kit::update_stepper(page.steppers[stepper++], row.value, row.can_less, row.can_more);
  }
  if (page.save_group != nullptr) ui_kit::update_save_group(page.save_group, view.is_dirty);
  show_notice(page.notice, view.has_failed);
}

}  // namespace settings::ui
