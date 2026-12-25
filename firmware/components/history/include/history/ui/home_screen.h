#pragma once
// HOME's widgets (Home.dc.html), built from a HomeView: the readouts, the heat map and the split bar; and its OTHER
// ROUTINE layer.
#include <functional>
#include <span>
#include <string>

#include "history/ui/home_view.h"
#include "lvgl.h"
#include "ui_kit/widgets.h"

namespace history::ui {

// Fills the frame's content area (empty, or cleared by the caller).
void fill_home(lv_obj_t* content, const HomeView& view);

// A routine of the OTHER ROUTINE layer.
struct RoutineRow {
  std::string name;  // the user's own text
  std::string tag;   // the variant it would be done with next; empty: none
};

// The layer listing the routines. A tap on a row closes nothing: on_pick closes the layer (ui_kit::close_layer).
ui_kit::Layer open_other_routines(lv_obj_t* screen, std::string_view title, std::span<const RoutineRow> routines,
                                  const std::function<void(int32_t index)>& on_pick);

}  // namespace history::ui
