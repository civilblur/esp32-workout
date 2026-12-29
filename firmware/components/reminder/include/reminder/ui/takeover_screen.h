#pragma once
// The reminder takeover on the screen (reminder/ui/takeover_view.h; ReminderTakeover.dc.html).
#include "lvgl.h"
#include "reminder/ui/takeover_view.h"

namespace reminder::ui {

// The layer, on LVGL's top layer at its back, so the wake overlay (a dark screen's first touch) stays over it. Only
// DISMISS takes a tap; a press anywhere else does nothing to the screen under it. Returns its root (lv_obj_delete
// closes it).
lv_obj_t* open_takeover(const TakeoverView& view);

}  // namespace reminder::ui
