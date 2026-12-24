#pragma once
// Settings' Wi-Fi page, built from its view (wifi_view.h).
#include "lvgl.h"
#include "settings/ui/wifi_view.h"

namespace settings::ui {

// A page on show. Its objects go with the screen.
struct WifiPage {
  lv_obj_t* screen = nullptr;      // its first child is the status bar
  lv_obj_t* column = nullptr;      // scrolls
  lv_obj_t* joined_row = nullptr;  // nullptr with nothing joined; the signal glyphs go on it
};

// Builds the page and loads it.
WifiPage open_wifi_page(const WifiView& view);

}  // namespace settings::ui
