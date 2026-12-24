#pragma once
// The boot screen: the plain heading "SIBYL SYSTEM OS V<x.y.z>" on a screen of its own, shown while the board starts.
#include "lvgl.h"

namespace ui_kit {

// Builds the boot screen and loads it. parent: nullptr makes a new screen (ui_kit::make_screen); else the heading is
// added to that object. Returns the object holding the heading (main deletes it once the app's first screen is up).
lv_obj_t* make_boot_screen(lv_obj_t* parent);

}  // namespace ui_kit
