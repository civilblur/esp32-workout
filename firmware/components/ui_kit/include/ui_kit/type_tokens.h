#pragma once
// Type tokens: the only way a screen picks how text looks. Each is a font (size and weight), a line height and a
// letter spacing. Screens pass &kType*; no screen names a font.
//
// The text scale is iOS's default text styles (Dynamic Type "Large") times one factor, 1.2, for this 4" 480 px
// screen read from 0.5–3 m (body 17 pt → 20 px); size and line height scaled alike and rounded to whole px. Weights
// as iOS: Regular for body and footnote, Semibold for headline and titles. The countdown is a display style outside
// the text scale (like iOS's Timer and Clock), Inter Bold with tabular digits; its verb and unit come from the text
// scale.
//
//   token                 iOS style    font                  size  line height  weight
//   kTypeFootnote         Footnote     font_footnote         16    22           Regular
//   kTypeBody             Body         font_body             20    26           Regular
//   kTypeHeadline         Headline     font_headline         20    26           Semibold
//   kTypeTitle2           Title 2      font_title2           26    34           Semibold
//   kTypeCountdown        (display)    font_countdown        64    56           Bold, tracking −2
//   kTypeCountdownLarge   (display)    font_countdown_large  140   108          Bold, tracking −4
//   kTypeIcon             (icon)       font_icon             24    24           Material Symbols, filled
//   kTypeIconTab          (icon)       font_icon_tab         26    26           Material Symbols, filled
//   kTypeIconLarge        (icon)       font_icon_large       48    46           Material Symbols, filled
//
// The icon tokens draw the glyphs of ui_kit/icons.h (make_icon): kTypeIcon beside body and headline text,
// kTypeIconTab in the tab bar, kTypeIconLarge for a large symbol on its own (an empty state). An icon's line box is
// its glyphs' box, so a flex row that centres its items centres the icon on the text beside it.
//
// The fonts are 4 bpp anti-aliased: any pixel size renders cleanly, so the sizes follow the scale, not the pixel grid.
#include <cstdint>

#include "lvgl.h"
#include "ui_kit/fonts.h"

namespace ui_kit {

struct TypeStyle {
  const lv_font_t* font;
  int32_t line_height;          // px: the height of one line of this style
  int32_t letter_space;         // px; negative is tighter
  const TypeStyle* smaller;     // the style one step down (a secondary language's line under this one)
};

inline constexpr TypeStyle kTypeFootnote{&font_footnote, 22, 0, &kTypeFootnote};
inline constexpr TypeStyle kTypeBody{&font_body, 26, 0, &kTypeFootnote};
inline constexpr TypeStyle kTypeHeadline{&font_headline, 26, 0, &kTypeFootnote};
inline constexpr TypeStyle kTypeTitle2{&font_title2, 34, 0, &kTypeBody};
inline constexpr TypeStyle kTypeCountdown{&font_countdown, 56, -2, &kTypeTitle2};
inline constexpr TypeStyle kTypeCountdownLarge{&font_countdown_large, 108, -4, &kTypeCountdown};
inline constexpr TypeStyle kTypeIcon{&font_icon, 24, 0, &kTypeIcon};
inline constexpr TypeStyle kTypeIconTab{&font_icon_tab, 26, 0, &kTypeIcon};
inline constexpr TypeStyle kTypeIconLarge{&font_icon_large, 46, 0, &kTypeIconTab};

// Sets an object's text to the style: font, letter spacing, and the space between wrapped lines that gives the
// style's line height.
inline void set_type(lv_obj_t* obj, const TypeStyle* type, lv_style_selector_t selector = 0) {
  lv_obj_set_style_text_font(obj, type->font, selector);
  lv_obj_set_style_text_letter_space(obj, type->letter_space, selector);
  lv_obj_set_style_text_line_space(obj, type->line_height - lv_font_get_line_height(type->font), selector);
}

}  // namespace ui_kit
