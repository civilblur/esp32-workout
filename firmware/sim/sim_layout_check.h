// The layout system's checks (docs/superpowers/specs/2026-12-03-layout-system.md, section 4), run on every
// scenario's settled screen after the text check (sim_main):
//  1. Line boxes: every label is made by ui_kit in a type role and is that role's line box tall (a whole number of
//     line boxes when it wraps); every icon is its icon box tall.
//  2. Spacing: a flex container with a non-zero padding or gap is one ui_kit made (tagged with a spacing role); and in
//     every stack and line, the visible gaps between neighbours of one spacing role (texts from their capitals'
//     top to their descent, icons, bars and boxes by their drawn box) are equal on the screen within 1 px, for the same
//     kinds of neighbour.
//  3. The keyboard (mockup Keyboard.dc.html): the space bar starts 4 px after the page key and is 10/18 of the row's
//     key room wide (within 2 px); the keyboard is 228 px tall and ends at y 479; every key is 52 px tall; the last key
//     row ends at y 471.
//  4. Sizes per layout: every object with a layout key ("section_header", "row_icon" …) is recorded in the file
//     named by SIM_LAYOUT_JSON (one JSON object per line; tools/check_layout.py compares them within a family).
//  5. Centred labels: in every object tagged centred (a tab, a segment, a button), each row of ink (a text line, an
//     icon, or an icon and its words side by side) has its centre on the object's centre across, within 1 px.
#pragma once

#include <cstdint>
#include <string_view>

#include "lvgl.h"

namespace sim {

// Whether two colours are one on the panel (RGB565).
bool is_same_on_panel(lv_color_t a, lv_color_t b);
// Whether the panel draws `want` at (x, y).
bool is_sim_pixel(int32_t x, int32_t y, lv_color_t want);

void check_layout_system(std::string_view scenario_name);

}  // namespace sim
