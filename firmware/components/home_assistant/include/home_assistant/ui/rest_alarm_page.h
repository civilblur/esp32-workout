#pragma once
// The Rest alarm on Home Assistant page (RestAlarm.dc.html), built from its view (rest_alarm_views.h): a page over the
// SETTINGS tab. Thin: the controller gives the page its new view (a choice, a pick, SEND TEST's answer, Home
// Assistant's status, a store change) and fill_rest_alarm_page builds the column again. Never call it from a control's
// own event: it deletes the control.
#include "home_assistant/ui/rest_alarm_views.h"
#include "lvgl.h"

namespace home_assistant {

struct RestAlarmPage {
  lv_obj_t* screen = nullptr;  // its first child is the status bar
  lv_obj_t* column = nullptr;  // scrolls
};

RestAlarmPage open_rest_alarm_page(const RestAlarmView& view);  // builds the page and loads it
void fill_rest_alarm_page(const RestAlarmPage& page, const RestAlarmView& view);

}  // namespace home_assistant
