#pragma once
// The Brightness, Auto-dim and Sleep pages (ScreenBrightness.dc.html, AutoDim.dc.html, Sleep.dc.html), built from
// their views (screen_views.h): a page over the SETTINGS tab with ‹ and its title. Thin: the controller writes each
// change to the ScreenService and gives the page its new view.
#include <array>
#include <string_view>

#include "display/ui/screen_views.h"
#include "lvgl.h"

namespace display::ui {

// A page on show. Its objects go with the screen; screen's first child is the status bar.
struct BrightnessPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* readout = nullptr;  // the level, a text line (number, unit)
  lv_obj_t* slider_row = nullptr;
};
// Builds the page and loads it.
BrightnessPage open_brightness_page(const BrightnessView& view);
// The readout while the slider moves.
void update_brightness_readout(const BrightnessPage& page, std::string_view level_text, std::string_view unit);

struct AutoDimPage {
  lv_obj_t* screen = nullptr;
  lv_obj_t* after_stepper = nullptr;
  lv_obj_t* by_stepper = nullptr;
  lv_obj_t* by_name = nullptr;
  lv_obj_t* only_row = nullptr;
  lv_obj_t* only_name = nullptr;
  lv_obj_t* note = nullptr;
};
AutoDimPage open_auto_dim_page(const AutoDimView& view);
void update_auto_dim_page(const AutoDimPage& page, const AutoDimView& view);  // in place: nothing is rebuilt

struct SleepPage {
  lv_obj_t* screen = nullptr;
  std::array<lv_obj_t*, 2> pickers{};      // OFF FROM's wheels, TO's
  std::array<lv_obj_t*, 2> time_labels{};
  lv_obj_t* note = nullptr;
  lv_obj_t* stay_on_list = nullptr;  // Stay on while someone is there: hidden without a presence sensor
};
SleepPage open_sleep_page(const SleepView& view);
// The wheels' fade, the line under them and whether Stay on while someone is there shows.
void update_sleep_page(const SleepPage& page, const SleepView& view);

}  // namespace display::ui
