// LVGL configuration for the desktop simulator (LVGL v9.2.2).
// Options not set here take LVGL's defaults (all widgets on), as on the device.
#ifndef LV_CONF_H
#define LV_CONF_H

// Display: the device's panel is RGB565, 480×480.
#define LV_COLOR_DEPTH 16

// Memory and OS: one thread, LVGL's own heap.
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (4 * 1024 * 1024)
#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 16

// Logging: warnings to stdout.
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

// Fonts: the large glyph format, as on the device (CONFIG_LV_FONT_FMT_TXT_LARGE=y). Missing glyphs show as a box.
#define LV_FONT_FMT_TXT_LARGE 1
#define LV_USE_FONT_PLACEHOLDER 1
#define LV_USE_FONT_COMPRESSED 0

// Features. The QR code (the phone setup page's QR screen) is off in LVGL's defaults: on here and on the device
// (CONFIG_LV_USE_QRCODE).
#define LV_USE_SNAPSHOT 1
#define LV_BUILD_EXAMPLES 0
#define LV_USE_QRCODE 1

// Simulator only: SDL2 window driver.
#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL2/SDL.h>
#define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_PARTIAL  // LVGL 9.2 turns an SDL window only in partial mode
#define LV_SDL_BUF_COUNT 1
#define LV_SDL_ACCELERATED 1
#define LV_SDL_FULLSCREEN 0
#define LV_SDL_DIRECT_EXIT 1
#define LV_SDL_MOUSEWHEEL_MODE LV_SDL_MOUSEWHEEL_MODE_ENCODER

#endif  // LV_CONF_H
