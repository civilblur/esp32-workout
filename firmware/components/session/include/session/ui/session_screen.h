#pragma once
// The session screen's widgets (SessionSet.dc.html), built from a SessionView.
#include "lvgl.h"
#include "session/ui/session_view.h"

namespace session::ui {

// Builds and loads the screen. It keeps the view's callbacks; they go with the screen.
lv_obj_t* open_session_screen(const SessionView& view);

// Shows view on an open_session_screen screen, in place; the list and the variant tags are built again only when they
// change. An open menu stays.
void update_session_screen(lv_obj_t* screen, const SessionView& view);

}  // namespace session::ui
