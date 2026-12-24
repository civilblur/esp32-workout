#pragma once
// The SIBYL palette as plain 0xRRGGBB numbers and the metrics that go with it (no LVGL, so host tests can read them).
// The values are the device mockups' colours (docs/mockups/project/*.dc.html, the `c` object); the panel has no alpha,
// so every blend is precomputed opaque on the background. No red, green or blue anywhere: a problem uses warn.
// tokens.h builds the LVGL palettes from these.
#include <cstdint>

namespace ui_kit {

struct PaletteRgb {
  uint32_t background;       // bg: the screen, and every card, key and field fill
  uint32_t label;            // fg: text
  uint32_t secondary_label;  // dim (62 %): labels, values, unselected tab, chevrons
  uint32_t separator;        // line: every 1 px line and outline
  uint32_t accent;           // marks, the selected outline, the caret
  uint32_t accent_text;      // accent text (the selected tab, a number)
  uint32_t accent_fill;      // a primary button, the selected segment, a pressed row or key
  uint32_t warn;             // a heads-up or a refusal: text and outline
  uint32_t off;              // the scroll thumb, a track, a disabled mark
};

inline constexpr PaletteRgb kDarkRgb{
    .background = 0x0B1016,
    .label = 0xF2F5F7,
    .secondary_label = 0x9A9EA2,
    .separator = 0x244B54,
    .accent = 0x5FD4E6,
    .accent_text = 0x5FD4E6,
    .accent_fill = 0x15282F,
    .warn = 0xE6B35F,
    .off = 0x3E4248,
};

inline constexpr PaletteRgb kLightRgb{
    .background = 0xFFFFFF,
    .label = 0x0A0A0A,
    .secondary_label = 0x676767,
    .separator = 0x80CEDF,
    .accent = 0x009DBF,
    .accent_text = 0x00809C,
    .accent_fill = 0xE0F3F7,
    .warn = 0x9A6417,
    .off = 0xC9C9C9,
};

// Metrics, in pixels.
inline constexpr int32_t kMargin = 20;       // screen edge to content
inline constexpr int32_t kRadius = 0;        // radius 0 everywhere
inline constexpr int32_t kSmallRadius = 0;
inline constexpr int32_t kButtonHeight = 48;

}  // namespace ui_kit
