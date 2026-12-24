#pragma once
// ROUTINES' widgets (Routines.dc.html), built from a RoutinesView.
#include <cstdint>

#include "lvgl.h"
#include "routines/ui/routines_view.h"

namespace routines::ui {

// Fills the frame's content area (empty): the rotation and the rows scroll, ADD ROUTINE stays under them. It takes the
// content's side and top padding away.
void fill_routines(lv_obj_t* content, const RoutinesView& view);
// How far a filled content is scrolled, and putting it back after a rebuild.
int32_t get_routines_scroll(lv_obj_t* content);
void set_routines_scroll(lv_obj_t* content, int32_t scroll_y);

}  // namespace routines::ui
