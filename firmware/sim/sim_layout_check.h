// The layout system's checks (docs/superpowers/specs/2026-12-03-layout-system.md, section 4), run on every
// scenario's settled screen after the text check (sim_main):
//  1. Line boxes: every label is made by ui_kit in a type role and is that role's line box tall (a whole number of
//     line boxes when it wraps); every icon is its icon box tall.
//  2. Spacing: a flex container with a non-zero padding or gap is one ui_kit made (tagged with a spacing role); and in
//     every stack, line and card, the visible gaps between neighbours of one spacing role (texts from their capitals'
//     top to their descent, icons, bars and boxes by their drawn box) are equal on the screen within 1 px, for the same
//     kinds of neighbour. A card's text starts the same distance from its top and left edge in every card.
//  3. H1: on a screen with a value (a countdown or a leave time), the value's line box is the tallest of any text.
//  4. The keyboard's space bar is exactly in the middle of the keyboard (owner 2026-12-03), within 1 px.
//  5. Sizes per layout: every object with a layout key ("card_row", "tab_bar" …) is recorded in the file
//     named by SIM_LAYOUT_JSON (one JSON object per line; tools/check_layout.py compares them within a family).
//  6. Centred labels: in every object tagged centred (a tab, a segment, a button), each row of ink (a text line, an
//     icon, or an icon and its words side by side) has its centre on the object's centre across, within 1 px.
//  7. The ring: on the drawn pixels, every line inside the big countdown's ring stays Gap::columns inside the stroke's
//     inner edge, the value (digits, "Gå nu", a long countdown) Gap::in_group. Not the routes.* mockups (Task 38).
#pragma once

#include <string_view>

namespace sim {

void check_layout_system(std::string_view scenario_name);

}  // namespace sim
