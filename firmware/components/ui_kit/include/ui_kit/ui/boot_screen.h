#pragma once
// The boot screen: the plain heading "SIBYL SYSTEM OS V<x.y.z>" on a screen of its own, shown while the board starts.
#include <string>

#include "lvgl.h"

namespace ui_kit {

// Builds the boot screen and loads it. parent: nullptr makes a new screen (ui_kit::make_screen); else the heading is
// added to that object. Returns the object holding the heading (main deletes it once the app's first screen is up).
lv_obj_t* make_boot_screen(lv_obj_t* parent);

// The heading text the boot screen shows ("SIBYL SYSTEM OS V1.0.0"), for the boot log.
std::string boot_heading_text();

}  // namespace ui_kit
