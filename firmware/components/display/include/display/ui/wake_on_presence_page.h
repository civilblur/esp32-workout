#pragma once
// The Wake on presence page (WakeOnPresence.dc.html), built from its view (presence_views.h): a page over the
// SETTINGS tab with ‹ and its title, the PRESENCE SENSOR row and the lines under it. Thin: the controller gives the
// page its new view (a pick, the sensor's state, Home Assistant's status); update_wake_on_presence_page changes it in
// place.
#include <array>

#include "display/ui/presence_views.h"
#include "lvgl.h"

namespace display::ui {

// A page on show. Its objects go with the screen; screen's first child is the status bar.
struct WakeOnPresencePage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* sensor_row = nullptr;  // PRESENCE SENSOR: the name, the state, the chevron
  std::array<lv_obj_t*, 3> notes{};  // the lines under the row; those the view lacks are hidden
};

// Builds the page and loads it.
WakeOnPresencePage open_wake_on_presence_page(const WakeOnPresenceView& view);
void update_wake_on_presence_page(const WakeOnPresencePage& page, const WakeOnPresenceView& view);

}  // namespace display::ui
