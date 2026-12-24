#pragma once
// SETTINGS' widgets (Settings.dc.html), built from a SettingsView, and the About page.
#include <cstdint>
#include <functional>
#include <string>

#include "lvgl.h"
#include "settings/ui/settings_view.h"
#include "ui_kit/widgets.h"

namespace settings::ui {

// Fills the frame's content area (empty) with the scrolling list; it takes the content's side and top padding away.
void fill_settings(lv_obj_t* content, const SettingsView& view);
// The values, the steppers' ends and the notices of a filled content, in place: nothing is rebuilt.
void update_settings(lv_obj_t* content, const SettingsView& view);
// How far the list is scrolled, and putting it back after a rebuild.
int32_t get_settings_scroll(lv_obj_t* content);
void set_settings_scroll(lv_obj_t* content, int32_t scroll_y);

// The About page, loaded: the name, the version "1.2.3" and what the device is. Returns it.
ui_kit::Page open_about(const std::string& version, std::function<void()> on_back);

}  // namespace settings::ui
