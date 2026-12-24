#pragma once
// A drag never ends as a tap (owner bug report 2026-12-13, "Drag still taps": a drag across a page that doesn't scroll
// tapped the row it started on). LVGL sends CLICKED on release whenever no scroll started, however far the finger
// went; the tap guard drops the CLICKED and SHORT_CLICKED of a press that went kTapSlopPx or more (tokens.h) from where
// it began at any point, out and back too (ui_kit/tap_travel.h), before any object sees them (the input device's own
// event callback runs first; lv_indev_stop_processing). It follows the press in the device's read callback, which it
// wraps: call it after lv_indev_set_read_cb.
// Drags themselves (the time wheels, a reordered row, a scroll) are untouched: only the click at their end goes.
// The device's scroll limit is the same kTapSlopPx (LVGL's default is 10 px): a finger's jitter on a tap stays a tap,
// it no longer starts a scroll that eats the tap (owner 2026-12-13, "taps turning into scrolls"), and a press that
// moves kTapSlopPx scrolls (or drags) and never taps. One distance for both, so no press is neither.
// Started from esp32-music-display's ui_kit/ui/tap_guard.h. Main loop (LVGL's thread).
#include "lvgl.h"
#include "ui_kit/tokens.h"  // kTapSlopPx

namespace ui_kit {

// Once for each pointer input device: the board's touch panel, the simulator's finger, the serial finger.
void start_tap_guard(lv_indev_t* touch);

}  // namespace ui_kit
