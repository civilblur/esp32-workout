#pragma once
// How far a press has gone, for the tap guard (tap_guard.h), as pure numbers from the input device's reads. The start
// is the press's first point, kept until the finger lifts: LVGL pressing a new object mid-press (the one under the
// finger deleted by an update) does not move it (final review M3). The farthest the finger went from it counts, not
// where it lifts: a drag out and back still never taps (final review M2).
#include <cstdint>

namespace ui_kit {

struct TapTravel {
  bool is_pressed = false;
  int32_t start_x = 0;
  int32_t start_y = 0;
  int32_t farthest_px = 0;  // the larger of |dx| and |dy|, the most it was from the start
};

// One read of the device: pressed or not, at (x, y). A press starts at its first pressed read; each read while
// pressed, and the one that lifts it, moves farthest_px out. The numbers stay after the lift, for the click that
// follows it.
void note_tap_read(TapTravel& travel, bool is_pressed, int32_t x, int32_t y);

// The press went slop_px or more from where it began: a drag, so no click.
bool is_tap_drag(const TapTravel& travel, int32_t slop_px);

}  // namespace ui_kit
