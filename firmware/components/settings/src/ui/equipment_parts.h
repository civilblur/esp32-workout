#pragma once
// What the equipment pages share (internal to the settings slice).
#include "settings/ui/equipment_pages.h"

namespace settings::ui::parts {

// The page's frame: the header (‹ and the title, the SAVE group when the view saves) and the notice; not loaded.
EquipmentPage make_equipment_page(const EquipmentView& view);
// To the layout check every row is its whole box, tappable or not: rows with steppers, links and segments stand alike.
void use_whole_row(lv_obj_t* item);
// A list row with a stepper at the right, noted in page.steppers. Returns the row.
lv_obj_t* add_stepper_row(EquipmentPage& page, lv_obj_t* list, const EquipmentRow& row);

}  // namespace settings::ui::parts
