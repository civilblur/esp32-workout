#pragma once

// The board: Guition ESP32-4848S040 (480 × 480 ST7701S RGB panel, GT911 touch, PWM backlight). Pins, timing and the
// panel init sequence are in docs/HARDWARE.md. Device only: the host tests and the simulator never include this.
// Copied and cut down from esp32-music-display's board component: no SD card, no frame-locked refresh, no straight
// pixel writes; the flush, the rotation and the colour pass are the reference's.

#include <cstdint>

#include "lvgl.h"

namespace board {

// Starts the backlight (dark), the panel, esp_lvgl_port (its LVGL task included) and the touch, then turns the
// backlight to 100 %. Call once, before any LVGL call; aborts if the hardware does not answer.
// LVGL calls from any other task go between lvgl_port_lock and lvgl_port_unlock (esp_lvgl_port.h).
lv_display_t* start_board();

// Sets the backlight brightness: 0 = off, 100 = full. Values above 100 count as 100. The boot's; the display slice
// sets set_backlight_level.
void set_backlight_pct(uint8_t brightness_pct);
// Sets the backlight's level (GLOSSARY "Backlight curve"): 0 = off, 100 = full, a fraction during a fade, at the
// LEDC's full resolution (steps of about 0.05 %). The level is as the eye sees it: the LED's power follows
// to_backlight_power_pct (board/model/backlight_curve.h). Values outside 0…100 count as the nearest end.
void set_backlight_level(float level_pct);

// Turns the picture by rotation_deg (0, 90, 180 or 270; any other value counts as 0) and redraws it all; the touch
// follows (LVGL turns every point itself once its display is rotated: display::to_panel_point is that turn). Under the
// LVGL lock (the main loop holds it). Logs "rotation N: full redraw T ms (turning M ms)" once the new picture is drawn.
void set_display_rotation_deg(int32_t rotation_deg);

// The screen colour (K4, K5: colour adjustment and night shift): three tables, each RGB565 level to its new level
// (32 red, 64 green, 32 blue), applied to every area LVGL draws, and the whole screen redrawn. is_neutral: every level
// maps to itself, the pass is off. Under the LVGL lock (the main loop holds it).
void set_screen_color_tables(const uint8_t* red, const uint8_t* green, const uint8_t* blue, bool is_neutral);

// Called at each touch's start and end, from LVGL's touch read on the LVGL task (the LVGL lock held), before LVGL
// handles that edge: so a tap's note comes before its PRESSED event. It must only hand the touch on (post a job), never
// call LVGL. Set once, before the first touch counts; nullptr: none.
void set_touch_callback(void (*on_touch)());

}  // namespace board
