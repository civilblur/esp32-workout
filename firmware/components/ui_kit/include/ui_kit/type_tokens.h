#pragma once
// Type tokens: the only way a screen picks how text looks. Each is a font (size and weight), a line height and a
// letter spacing. Screens pass &kType*; no screen names a font.
//
// The SIBYL type scale (Saira, wdth 100; docs/superpowers/plans/2026-12-24-firmware-look.md, Global Constraints):
//
//   token                 font            px   line box  weight  tracking
//   kTypeLabel            font_label      12   16        500     +2
//   kTypeButton           font_button     15   20        500     +2
//   kTypeBody             font_body       16   22        400     0
//   kTypeItem             font_item       20   26        400     0
//   kTypeTitle            font_title      28   32        300     +1
//   kTypeReadout          font_readout    44   44        300     0     (tabular)
//   kTypeIcon             font_icon       22   22        Material Symbols, outline
//   kTypeIconTab          font_icon_tab   20   20        Material Symbols, outline
//   kTypeIconSmall        font_icon_small 16   16        Material Symbols, outline
//
// The icon tokens draw the glyphs of ui_kit/icons.h (make_icon): kTypeIcon on the keyboard's keys, kTypeIconTab in
// the tab bar and the header, kTypeIconSmall in list rows. An icon's line box is its square em, the glyph centred in
// it, so a flex row that centres its items centres the icon on the text beside it. The upper-casing of label, button and title is the
// role's (ui_kit/roles.h).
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

inline constexpr TypeStyle kTypeLabel{&font_label, 16, 2, &kTypeLabel};
inline constexpr TypeStyle kTypeButton{&font_button, 20, 2, &kTypeLabel};
inline constexpr TypeStyle kTypeBody{&font_body, 22, 0, &kTypeLabel};
inline constexpr TypeStyle kTypeItem{&font_item, 26, 0, &kTypeBody};
inline constexpr TypeStyle kTypeTitle{&font_title, 32, 1, &kTypeItem};
inline constexpr TypeStyle kTypeReadout{&font_readout, 44, 0, &kTypeTitle};
inline constexpr TypeStyle kTypeIcon{&font_icon, 22, 0, &kTypeIcon};
inline constexpr TypeStyle kTypeIconTab{&font_icon_tab, 20, 0, &kTypeIcon};
inline constexpr TypeStyle kTypeIconSmall{&font_icon_small, 16, 0, &kTypeIconTab};

// Sets an object's text to the style: font, letter spacing, and the space between wrapped lines that gives the
// style's line height.
inline void set_type(lv_obj_t* obj, const TypeStyle* type, lv_style_selector_t selector = 0) {
  lv_obj_set_style_text_font(obj, type->font, selector);
  lv_obj_set_style_text_letter_space(obj, type->letter_space, selector);
  lv_obj_set_style_text_line_space(obj, type->line_height - lv_font_get_line_height(type->font), selector);
}

}  // namespace ui_kit
