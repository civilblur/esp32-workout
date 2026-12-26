#pragma once
// The session screen's widgets (SessionSet.dc.html), built from a SessionView.
#include <cstdint>
#include <functional>
#include <memory>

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

// A layer over the screen: how to load one dumbbell (GLOSSARY "Dumbbell view"). ENTERED is a stepper (- and +, a long
// press repeats); USE closes the layer, then calls on_use with its load; × closes it.
struct DumbbellLayerActions {
  std::function<void(int32_t weight_g)> on_use;
  std::function<void()> on_less;
  std::function<void()> on_more;
};
struct DumbbellLayerState;  // the open layer's widgets
using DumbbellLayerRef = std::shared_ptr<DumbbellLayerState>;
DumbbellLayerRef open_dumbbell_layer(lv_obj_t* screen, const DumbbellView& view, DumbbellLayerActions actions);
// Shows view on the open layer, in place: the plates move (ui_kit::update_dumbbell_drawing), figures and words change at
// once. The EACH SIDE line keeps the tallest it has been, so the drawing never moves back up. Nothing once it is closed.
void update_dumbbell_layer(const DumbbellLayerRef& layer, const DumbbellView& view);
bool is_dumbbell_layer_open(const DumbbellLayerRef& layer);

}  // namespace session::ui
