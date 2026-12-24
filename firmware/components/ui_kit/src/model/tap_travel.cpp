#include "ui_kit/tap_travel.h"

#include <algorithm>
#include <cstdlib>

namespace ui_kit {

void note_tap_read(TapTravel& travel, bool is_pressed, int32_t x, int32_t y) {
  if (is_pressed && !travel.is_pressed) {
    travel = {.is_pressed = true, .start_x = x, .start_y = y, .farthest_px = 0};
    return;
  }
  if (!travel.is_pressed) return;  // still up
  travel.farthest_px = std::max({travel.farthest_px, std::abs(x - travel.start_x), std::abs(y - travel.start_y)});
  travel.is_pressed = is_pressed;
}

bool is_tap_drag(const TapTravel& travel, int32_t slop_px) { return travel.farthest_px >= slop_px; }

}  // namespace ui_kit
