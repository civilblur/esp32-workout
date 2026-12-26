#pragma once
// The light follow page (LightFollow.dc.html), built from its view (light_follow_views.h): a page over the SETTINGS tab
// with ‹ (back to Brightness) and its title. Thin: the controller writes each change and gives the page its new view;
// update_light_follow_page changes it in place (the light's level, Home Assistant's status, a slider), never rebuilding
// it.
#include "display/ui/light_follow_views.h"
#include "lvgl.h"

namespace display::ui {

// A page on show. Its objects go with the screen; screen's first child is the status bar.
struct LightFollowPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* light_row = nullptr;  // REFERENCE LIGHT
  lv_obj_t* reference_max_row = nullptr;
  lv_obj_t* range_row = nullptr;  // SCREEN FLOOR, SCREEN CEILING
  lv_obj_t* light_off_row = nullptr;
  lv_obj_t* panel = nullptr;
  lv_obj_t* light_readout = nullptr;  // LIGHT's number and unit
  lv_obj_t* screen_readout = nullptr;
  lv_obj_t* sun = nullptr;    // DAY / NIGHT
  lv_obj_t* chart = nullptr;
  lv_obj_t* kept = nullptr;   // the warn line over the panel's bottom
  lv_obj_t* notes[2] = {nullptr, nullptr};  // under the row: no light, logged out
};

// Builds the page and loads it.
LightFollowPage open_light_follow_page(const LightFollowView& view);
void update_light_follow_page(const LightFollowPage& page, const LightFollowView& view);

}  // namespace display::ui
