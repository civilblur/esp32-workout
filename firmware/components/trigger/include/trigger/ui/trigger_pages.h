#pragma once
// The trigger buttons page (TriggerButtons.dc.html) and a trigger button's page (TriggerEdit.dc.html), built from
// their views (trigger_views.h): pages over the SETTINGS tab. Thin: the controller gives a page its new view (a pick,
// a typed label, a switch, Home Assistant's status, a store change) and fill_* builds the page's column again. Never
// call fill_* from a row's own event: it deletes the row.
#include "lvgl.h"
#include "trigger/ui/trigger_views.h"

namespace trigger::ui {

// A page on show. Its objects go with the screen; screen's first child is the status bar.
struct TriggerListPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* column = nullptr;  // scrolls
};

struct TriggerEditPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* column = nullptr;
  lv_obj_t* save_group = nullptr;
};

// Builds the page and loads it.
TriggerListPage open_trigger_list_page(const TriggerListView& view);
void fill_trigger_list_page(const TriggerListPage& page, const TriggerListView& view);

TriggerEditPage open_trigger_edit_page(const TriggerEditView& view);
void fill_trigger_edit_page(const TriggerEditPage& page, const TriggerEditView& view);

}  // namespace trigger::ui
