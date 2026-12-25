#pragma once
// The SIBYL palette as plain 0xRRGGBB numbers and the metrics that go with it (no LVGL, so host tests can read them).
// The values are the device mockups' colours (docs/mockups/project/*.dc.html, the `c` object); the panel has no alpha,
// so every blend is precomputed opaque on the background. No red, green or blue: a problem uses warn. The one
// exception is the boot screen's BootRgb below (docs/DESIGN-LANGUAGE.md, "Boot screen exception").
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

// The boot screen's own colours (Boot.dc.html "COLOUR BY STATE"; GLOSSARY "Boot screen"): a background darker than
// bg so the glow reads, and the three state colours, which only the rings, the number, the verdict and the current boot
// line take (labels and lines keep the palette above). The safe start's red-magenta is the one red: nowhere else.
struct BootRgb {
  uint32_t background;
  uint32_t clear;    // cyan: scanning, and a coefficient under 100
  uint32_t clouded;  // amber: from 100 (CLOUDING, CLOUDED)
  uint32_t safe;     // red-magenta: the safe start only
};
inline constexpr BootRgb kBootDarkRgb{.background = 0x060A0F, .clear = 0x5FD4E6, .clouded = 0xE6B35F, .safe = 0xFF4F7B};
// Light: the light palette's accent text and warn, and a red-magenta dark enough for 4.5:1 on white.
inline constexpr BootRgb kBootLightRgb{.background = 0xFFFFFF, .clear = 0x00809C, .clouded = 0x9A6417, .safe = 0xC8104A};

// The muscle group hues (DESIGN-LANGUAGE "Muscle group colours"): each is a front-view group's colour and, mixed
// toward the label colour, its back-view partner's (exercises/model/muscle_colours.h).
struct HueRgb {
  uint32_t dark;
  uint32_t light;
};
inline constexpr HueRgb kHueBlue{0x3D9BFF, 0x0066E6};
inline constexpr HueRgb kHueOrange{0xFF6F1F, 0xE85500};
inline constexpr HueRgb kHueViolet{0xA58CFF, 0x5B2EE6};
inline constexpr HueRgb kHueYellow{0xFFBF1A, 0xC98500};
inline constexpr HueRgb kHueMagenta{0xFF4D9A, 0xC8006A};
inline constexpr HueRgb kHueGreen{0x26D158, 0x00A832};

// Metrics, in pixels.
inline constexpr int32_t kMargin = 20;       // screen edge to content
inline constexpr int32_t kRadius = 0;        // radius 0 everywhere
inline constexpr int32_t kSmallRadius = 0;
inline constexpr int32_t kButtonHeight = 48;

}  // namespace ui_kit
