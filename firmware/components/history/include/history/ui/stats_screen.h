#pragma once
// STATS' widgets (Stats.dc.html), built from a StatsView, and its exercise picker.
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "history/ui/stats_view.h"
#include "lvgl.h"
#include "ui_kit/widgets.h"

namespace history::ui {

// Fills the frame's content area (empty, or cleared by the caller).
void fill_stats(lv_obj_t* content, const StatsView& view);

// The layer listing the exercises (their own text), the shown one checked. A tap on a row closes nothing: on_pick
// closes the layer (ui_kit::close_layer).
ui_kit::Layer open_stats_picker(lv_obj_t* screen, std::string_view title, std::span<const std::string> names,
                                int32_t selected, const std::function<void(int32_t index)>& on_pick);

}  // namespace history::ui
