#pragma once
// The UI kit's design tokens: every colour, size and distance a screen uses. Screens use these, never a raw value.
//
// Colours are the SIBYL palette (palette.h: nine colours, dark by default and light), switchable with set_appearance.
//
// Which text colour goes on which background:
//   kColorLabel, kColorSecondaryLabel  on kColorBackground, kColorPressed
//   kColorAccentText                   on kColorBackground, kColorAccentFill
//   kColorWarn (as text)               on kColorBackground
//   kColorOff                          only for disabled marks and chevrons, never for text that must be read
#include <cstdint>

#include "lvgl.h"
#include "ui_kit/palette.h"

namespace ui_kit {

// 0xRRGGBB to an LVGL colour, usable in constant expressions.
constexpr lv_color_t to_color(uint32_t rgb) {
  return lv_color_t{.blue = static_cast<uint8_t>(rgb & 0xFF),
                    .green = static_cast<uint8_t>((rgb >> 8) & 0xFF),
                    .red = static_cast<uint8_t>((rgb >> 16) & 0xFF)};
}

// The appearance (owner decision 2026-12-03: Light and Dark, Dark by default). Every interface colour comes from the
// active Palette; set_appearance switches it, and screens built after that use the new colours (a screen already on
// display keeps the colours it was built with: rebuild it).
enum class Appearance { dark, light };

struct Palette {
  lv_color_t background;
  lv_color_t label;
  lv_color_t secondary_label;
  lv_color_t separator;
  lv_color_t accent;
  lv_color_t accent_text;
  lv_color_t accent_fill;
  lv_color_t warn;
  lv_color_t off;
};

constexpr Palette make_palette(const PaletteRgb& rgb) {
  return Palette{.background = to_color(rgb.background),
                 .label = to_color(rgb.label),
                 .secondary_label = to_color(rgb.secondary_label),
                 .separator = to_color(rgb.separator),
                 .accent = to_color(rgb.accent),
                 .accent_text = to_color(rgb.accent_text),
                 .accent_fill = to_color(rgb.accent_fill),
                 .warn = to_color(rgb.warn),
                 .off = to_color(rgb.off)};
}

inline constexpr Palette kDarkPalette = make_palette(kDarkRgb);
inline constexpr Palette kLightPalette = make_palette(kLightRgb);

// The active palette (dark until set_appearance is called). Read it through the kColor* names below.
inline Palette active_palette = kDarkPalette;

inline const Palette& get_palette() { return active_palette; }
inline Appearance active_appearance = Appearance::dark;
inline Appearance get_appearance() { return active_appearance; }
inline void set_appearance(Appearance appearance) {
  active_appearance = appearance;
  active_palette = appearance == Appearance::dark ? kDarkPalette : kLightPalette;
}

// The palette's colours by their token names. References: they follow set_appearance. The names that came from the iOS
// look stay as aliases of the nine colours, so a widget says what it is (a card, a key) and the palette says how it
// looks; every card, key and field fill is the background, a pressed or selected fill is accent_fill.
inline const lv_color_t& kColorBackground = active_palette.background;
inline const lv_color_t& kColorGroupedBackground = active_palette.background;
inline const lv_color_t& kColorSeparator = active_palette.separator;
inline const lv_color_t& kColorLabel = active_palette.label;
inline const lv_color_t& kColorSecondaryLabel = active_palette.secondary_label;
inline const lv_color_t& kColorTertiaryLabel = active_palette.off;
inline const lv_color_t& kColorAccent = active_palette.accent;
inline const lv_color_t& kColorAccentText = active_palette.accent_text;
inline const lv_color_t& kColorAccentFill = active_palette.accent_fill;
inline const lv_color_t& kColorWarn = active_palette.warn;
inline const lv_color_t& kColorOff = active_palette.off;
inline const lv_color_t& kColorPressed = active_palette.accent_fill;
inline const lv_color_t& kColorFill = active_palette.off;  // a switch's or slider's track
inline const lv_color_t& kColorSelectedFill = active_palette.accent_fill;
inline const lv_color_t& kColorChevron = active_palette.off;
inline const lv_color_t& kColorKeyboard = active_palette.background;
inline const lv_color_t& kColorKey = active_palette.background;
inline const lv_color_t& kColorKeySpecial = active_palette.accent_fill;
inline const lv_color_t& kColorKeyLabel = active_palette.label;
// The text on an accent fill (a filled button): the background colour, dark on cyan.
inline const lv_color_t& kColorOnFill = active_palette.background;

// The spacing scale, in pixels: every margin, padding, gap and row height in screen code is one of these (or a name
// below made from them). kSpace2 is for optical nudges only.
inline constexpr int32_t kSpace2 = 2;
inline constexpr int32_t kSpace4 = 4;
inline constexpr int32_t kSpace8 = 8;
inline constexpr int32_t kSpace12 = 12;
inline constexpr int32_t kSpace16 = 16;
inline constexpr int32_t kSpace24 = 24;
inline constexpr int32_t kSpace32 = 32;
inline constexpr int32_t kSpace48 = 48;
inline constexpr int32_t kSpace64 = 64;

// The text cursor's blink, on and off (iOS's rate).
inline constexpr uint32_t kCursorBlinkMs = 500;

inline constexpr int32_t kGap = kSpace8;                         // between items in a row or column
inline constexpr int32_t kMinTouchPx = kSpace48;                 // the smallest thing a finger must hit
// A press that moves less is a tap, one that moves this far a scroll or a drag (tap_guard.h: the tap guard and the
// scroll limit). 16 px, about 2.4 mm on the 4" panel: above a fingertip's jitter and roll on the GT911 (LVGL's 10 px
// let a tap start a scroll), still short enough that a short flick scrolls at once; esp32-music-display's tap slop.
inline constexpr int32_t kTapSlopPx = kSpace16;
inline constexpr int32_t kRowHeight = kSpace48 + kSpace8;        // 56: a list row, button or bar with one line
inline constexpr int32_t kBilingualRowHeight = kSpace64 + kSpace8;  // 72: the same with a second line below
inline constexpr int32_t kSeparatorPx = 1;

}  // namespace ui_kit
