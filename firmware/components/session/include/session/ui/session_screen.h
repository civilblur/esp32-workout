#pragma once
// The session screen's widgets (SessionSet.dc.html), built from a SessionView.
#include <functional>

#include "exercises/model/exercise.h"
#include "lvgl.h"
#include "session/ui/dumbbell_view.h"
#include "session/ui/session_view.h"

namespace session::ui {

// Builds and loads the screen. It keeps the view's callbacks; they go with the screen.
lv_obj_t* open_session_screen(const SessionView& view);

// Shows view on an open_session_screen screen, in place; the list and the variant tags are built again only when they
// change. An open menu stays.
void update_session_screen(lv_obj_t* screen, const SessionView& view);

// The media bar's strip, 56 px at the foot under its line: empty, for the caller to fill (the media bar is the
// `media` slice's; it goes with the screen).
lv_obj_t* get_media_slot(lv_obj_t* screen);

// A layer over the screen: how to load one dumbbell (GLOSSARY "Dumbbell view"). Its USE button closes it, then calls
// on_use; × closes it.
void open_dumbbell_layer(lv_obj_t* screen, const DumbbellView& view, std::function<void()> on_use);

// A layer over the screen: the exercise's picture and its note; × is its only exit.
void open_how_to_layer(lv_obj_t* screen, const exercises::Exercise& exercise);

}  // namespace session::ui
