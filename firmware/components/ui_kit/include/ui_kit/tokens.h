#pragma once
// The UI kit's design tokens: every colour, size and distance a screen uses. Screens use these, never a raw value.
//
// Colours are iOS's system colours (Apple Human Interface Guidelines) in a switchable Palette: dark (the default,
// today's look) and light, so the device looks like an iPhone (REQUIREMENTS P3, P6). The artwork's colours live
// with its shapes (ui_kit/src/model/art_scene.cpp); SL's line colours below are the same in both appearances.
//
// Which text colour goes on which background:
//   kColorLabel, kColorSecondaryLabel  on kColorBackground, kColorGroupedBackground, kColorFill, kColorPressed
//   kColorYellow (the warning icon)    on kColorBackground, kColorGroupedBackground (gold on light, 4.7:1)
//   kColorAccent, kColorRed (as text)  on kColorBackground, kColorGroupedBackground, kColorPressed
//   kColorLabel                        on kColorAccent, kColorRed, kColorKey, kColorKeySpecial, kColorSelectedFill
//   kColorTertiaryLabel, kColorChevron  only for chevrons and disabled text, never for text that must be read
#include <cstdint>

#include "lvgl.h"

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
  // iOS system colours.
  lv_color_t background;          // systemBackground
  lv_color_t grouped_background;  // secondarySystemGroupedBackground: cards and grouped lists
  lv_color_t separator;           // opaqueSeparator
  lv_color_t label;               // label
  lv_color_t secondary_label;     // secondaryLabel
  lv_color_t tertiary_label;      // tertiaryLabel, opaque
  lv_color_t accent;              // systemBlue: links, buttons, selection
  lv_color_t green;               // systemGreen: switches on
  lv_color_t red;                 // systemRed: destructive buttons, problems
  lv_color_t orange;              // systemOrange: the replacement mark only (the accent bar of a hero after a missed one, A20)
  lv_color_t yellow;              // systemYellow
  lv_color_t pressed;             // systemGray5: a pressed row, the ring's track
  lv_color_t fill;                // systemFill: switch off, slider and bar tracks
  lv_color_t selected_fill;       // systemGray2: the selected segment
  lv_color_t chevron;             // tertiaryLabel on the grouped background
  lv_color_t keyboard;            // the on-screen keyboard
  lv_color_t key;                 // letter keys
  lv_color_t key_special;         // shift, delete, page keys
  lv_color_t key_label;           // the text on the keys
  lv_opa_t knob_edge_opa;         // the hairline that edges a white switch or slider knob (none where it shows anyway)
  // A card's soft shadow (owner 2026-12-13: iOS-like elevation in light mode; none in dark, where the card's lighter
  // fill already lifts it): its opacity, black, kCardShadowBlurPx soft and kCardShadowOfsYPx down.
  lv_opa_t card_shadow_opa;
  // The countdown's meanings (GLOSSARY "Screen words", note 5): one meaning per colour.
  lv_color_t countdown;           // a countdown with time left: neutral
  lv_color_t time_left;           // green: the ring full at "Gå nu" (while counting it is kLineBlue, owner 2026-12-13)
  lv_color_t past_leave_time;     // a past leave time: the number, "Gå nu" above it, the full ring
  lv_color_t old_data;            // old data (G3): the whole row
  // SMHI's orange and red warnings as TEXT (the weather card's warning line; owner 2026-12-13: the level's colour as
  // the text's), each at least 4.5:1 on the card (grouped_background). Their triangles keep the bright orange and red
  // (owner 2026-12-13: a darkened triangle turns brown and loses the warning).
  lv_color_t warning_orange_text;
  lv_color_t warning_red_text;
};

// iOS dark system colours (Apple HIG, dark appearance): today's look.
inline constexpr Palette kDarkPalette{
    .background = to_color(0x000000),
    .grouped_background = to_color(0x1C1C1E),
    .separator = to_color(0x38383A),
    .label = to_color(0xFFFFFF),
    .secondary_label = to_color(0x8E8E93),
    .tertiary_label = to_color(0x48484A),
    .accent = to_color(0x0A84FF),
    .green = to_color(0x30D158),
    .red = to_color(0xFF453A),
    .orange = to_color(0xFF9F0A),
    .yellow = to_color(0xFFD60A),
    .pressed = to_color(0x2C2C2E),
    .fill = to_color(0x39393D),
    .selected_fill = to_color(0x636366),
    .chevron = to_color(0x5A5A5F),
    .keyboard = to_color(0x1C1C1E),
    .key = to_color(0x5B5B5F),
    .key_special = to_color(0x3A3A3C),
    .key_label = to_color(0xFFFFFF),
    .knob_edge_opa = LV_OPA_TRANSP,  // a white knob already stands out on dark
    .card_shadow_opa = LV_OPA_TRANSP,
    .countdown = to_color(0xFFFFFF),
    .time_left = to_color(0x30D158),
    .past_leave_time = to_color(0xFF453A),
    .old_data = to_color(0x8E8E93),
    .warning_orange_text = to_color(0xFF9F0A),  // systemOrange: 8.3:1 on 1C1C1E
    .warning_red_text = to_color(0xFF453A),   // systemRed, the red of red text (Tone::delayed): 5.0:1 on 1C1C1E
};

// iOS light system colours (Apple HIG, light appearance), grouped style: a first fill, to be tuned on the panel.
inline constexpr Palette kLightPalette{
    .background = to_color(0xF2F2F7),          // systemGroupedBackground
    .grouped_background = to_color(0xFFFFFF),  // secondarySystemGroupedBackground
    .separator = to_color(0xC6C6C8),
    .label = to_color(0x000000),
    .secondary_label = to_color(0x6C6C70),     // secondaryLabel on white, opaque
    .tertiary_label = to_color(0xC4C4C6),
    .accent = to_color(0x007AFF),
    .green = to_color(0x34C759),
    .red = to_color(0xFF3B30),
    .orange = to_color(0xFF9500),
    .yellow = to_color(0x8A6700),              // systemYellow is unreadable on white: a gold at 4.7:1 on F2F2F7
    .pressed = to_color(0xE5E5EA),             // systemGray5
    .fill = to_color(0xE3E3E8),
    .selected_fill = to_color(0xFFFFFF),
    .chevron = to_color(0xC4C4C7),
    .keyboard = to_color(0xD1D3D9),
    .key = to_color(0xFFFFFF),
    .key_special = to_color(0xACB1B9),
    .key_label = to_color(0x000000),
    .knob_edge_opa = LV_OPA_COVER,  // a separator-grey hairline edges the white knob on white
    .card_shadow_opa = 72,  // about 28 % at the core: the edge reads against F2F2F7 at a glance, then fades out
    .countdown = to_color(0x000000),
    .time_left = to_color(0x34C759),
    .past_leave_time = to_color(0xFF3B30),
    .old_data = to_color(0x6C6C70),
    .warning_orange_text = to_color(0xB25000),  // a deep orange: 5.2:1 on white (FF9500 is 2.2:1), apart from the red
    .warning_red_text = to_color(0xD70015),   // systemRed, increased contrast: 5.4:1 on white (FF3B30 is 3.6:1)
};

// The active palette (dark until set_appearance is called). Read it through the kColor* names below.
inline Palette active_palette = kDarkPalette;

inline const Palette& get_palette() { return active_palette; }
inline Appearance active_appearance = Appearance::dark;
inline Appearance get_appearance() { return active_appearance; }
inline void set_appearance(Appearance appearance) {
  active_appearance = appearance;
  active_palette = appearance == Appearance::dark ? kDarkPalette : kLightPalette;
}

// The palette's colours by their token names. References: they follow set_appearance.
inline const lv_color_t& kColorBackground = active_palette.background;
inline const lv_color_t& kColorGroupedBackground = active_palette.grouped_background;
inline const lv_color_t& kColorSeparator = active_palette.separator;
inline const lv_color_t& kColorLabel = active_palette.label;
inline const lv_color_t& kColorSecondaryLabel = active_palette.secondary_label;
inline const lv_color_t& kColorTertiaryLabel = active_palette.tertiary_label;
inline const lv_color_t& kColorAccent = active_palette.accent;
inline const lv_color_t& kColorGreen = active_palette.green;
inline const lv_color_t& kColorRed = active_palette.red;
inline const lv_color_t& kColorOrange = active_palette.orange;
inline const lv_color_t& kColorYellow = active_palette.yellow;
inline const lv_color_t& kColorPressed = active_palette.pressed;
inline const lv_opa_t& kKnobEdgeOpa = active_palette.knob_edge_opa;
inline const lv_opa_t& kCardShadowOpa = active_palette.card_shadow_opa;
// The card shadow's softness (LVGL's shadow width: the blur) and its drop. Kept small: LVGL draws shadows in software
// on the ESP32-S3, and its cost grows with (width + radius)^2 per corner (LV_DRAW_SW_SHADOW_CACHE_SIZE is 0: no cache).
inline constexpr int32_t kCardShadowBlurPx = 20;
inline constexpr int32_t kCardShadowOfsYPx = 4;
inline const lv_color_t& kColorFill = active_palette.fill;
inline const lv_color_t& kColorSelectedFill = active_palette.selected_fill;
inline const lv_color_t& kColorChevron = active_palette.chevron;
inline const lv_color_t& kColorKeyboard = active_palette.keyboard;
inline const lv_color_t& kColorKey = active_palette.key;
inline const lv_color_t& kColorKeySpecial = active_palette.key_special;
inline const lv_color_t& kColorKeyLabel = active_palette.key_label;
inline const lv_color_t& kColorCountdown = active_palette.countdown;
inline const lv_color_t& kColorTimeLeft = active_palette.time_left;
inline const lv_color_t& kColorPastLeaveTime = active_palette.past_leave_time;
inline const lv_color_t& kColorOldData = active_palette.old_data;
inline const lv_color_t& kColorWarningOrangeText = active_palette.warning_orange_text;
inline const lv_color_t& kColorWarningRedText = active_palette.warning_red_text;
// White text on a coloured fill (a filled button, an alert's button): the same in both appearances.
inline constexpr lv_color_t kColorOnFill = to_color(0xFFFFFF);
// The dark "!" on the yellow warning triangle: black, readable on the yellow of both appearances.
inline constexpr lv_color_t kColorOnWarning = to_color(0x000000);
// The warning triangle's fill: iOS's yellow, the same in both appearances (the dark "!" carries the contrast).
inline constexpr lv_color_t kColorWarningFill = to_color(0xFFCC00);
// A missed or cancelled alternative row's time and badge (layout spec "Resväg card"): dimmed, half opacity.
inline constexpr lv_opa_t kOpaDimmed = LV_OPA_50;
// A cancelled departure's badge dot (the later line, an alternative row): dimmed, its number readable.
inline constexpr lv_opa_t kOpaCancelledDot = LV_OPA_40;

// The ends of the colour sliders (a dot at each end, no words): warm amber and cool blue for the warmth and the Night
// Shift temperature, green and magenta for the tint. The same in both appearances.
inline constexpr lv_color_t kColorWarm = to_color(0xFFA928);
inline constexpr lv_color_t kColorCool = to_color(0x5AB4FF);
inline constexpr lv_color_t kColorTintGreen = to_color(0x34C759);
inline constexpr lv_color_t kColorTintMagenta = to_color(0xD6409F);

// SL line colours (REQUIREMENTS A11). Subway: Wikipedia, Module:Adjacent stations/Stockholm Metro (the colours of
// SL's network map), read 2026-12-02: green 04a64b (17, 18, 19), red dc0d15 (13, 14), blue 008dd0 (10, 11).
inline constexpr lv_color_t kLineGreen = to_color(0x04A64B);
inline constexpr lv_color_t kLineRed = to_color(0xDC0D15);
inline constexpr lv_color_t kLineBlue = to_color(0x008DD0);
// Buses: no published value found (Wikipedia's SL modules and the bus articles give none, 2026-12-02). Blue trunk
// buses (stombussar) and the regular red buses use the subway blue and red until SL's own values are found.
inline constexpr lv_color_t kLineBusBlue = kLineBlue;
inline constexpr lv_color_t kLineBusRed = kLineRed;
// Commuter train (pendeltåg): Wikipedia, Module:Adjacent stations/Stockholm commuter rail, its default for every line
// (40-48), read 2026-12-06: ff49a5.
inline constexpr lv_color_t kLineCommuterTrain = to_color(0xFF49A5);
// Local train (Roslagsbanan, Saltsjöbanan, Lidingöbanan), tram (Tvärbanan, Spårväg City, Nockebybanan) and boat: no
// published value found (2026-12-06), so a neutral grey (iOS systemGray) that looks like no real line (never the red
// subway's), until SL's own values are found (tracked in the Task 17 report).
inline constexpr lv_color_t kLineUnverified = to_color(0x8E8E93);
inline constexpr lv_color_t kLineLocalTrain = kLineUnverified;
inline constexpr lv_color_t kLineTram = kLineUnverified;
inline constexpr lv_color_t kLineBoat = kLineUnverified;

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
inline constexpr int32_t kMargin = kSpace16;                     // screen edge to content; text inset in rows
inline constexpr int32_t kMinTouchPx = kSpace48;                 // the smallest thing a finger must hit
// A press that moves less is a tap, one that moves this far a scroll or a drag (tap_guard.h: the tap guard and the
// scroll limit). 16 px, about 2.4 mm on the 4" panel: above a fingertip's jitter and roll on the GT911 (LVGL's 10 px
// let a tap start a scroll), still short enough that a short flick scrolls at once; esp32-music-display's tap slop.
inline constexpr int32_t kTapSlopPx = kSpace16;
inline constexpr int32_t kRowHeight = kSpace48 + kSpace8;        // 56: a list row, button or bar with one line
inline constexpr int32_t kBilingualRowHeight = kSpace64 + kSpace8;  // 72: the same with a second line below
inline constexpr int32_t kRadius = kSpace12;                     // grouped lists, buttons, fields
inline constexpr int32_t kSmallRadius = kSpace8;                 // the picker band, small chips
inline constexpr int32_t kSeparatorPx = 1;

}  // namespace ui_kit
