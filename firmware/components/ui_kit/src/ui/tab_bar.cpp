// make_tab_bar: equal tabs at the bottom, the icon (ui_kit/icons.h) above the label as on the iPhone, the selected one
// in the accent colour.
#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kTabIconPx = 20;  // the tab icon's box: font_icon_tab, above the 16 px label, gap 4

// The glyph's Material Symbols icon, nullptr for none.
const char* get_tab_glyph_icon(TabGlyph glyph) {
  switch (glyph) {
    case TabGlyph::none:
      return nullptr;
    case TabGlyph::home:
      return kIconHome;
    case TabGlyph::routines:
      return kIconRoutines;
    case TabGlyph::stats:
      return kIconStats;
    case TabGlyph::music:
      return kIconMusic;
    case TabGlyph::settings:
      return kIconSettings;
  }
  return nullptr;
}

// The tab's icon: an image when given, else the glyph's Material Symbols icon.
void make_tab_icon(lv_obj_t* parent, const TabItem& item, lv_color_t color) {
  if (item.icon != nullptr) {
    lv_obj_t* image = lv_image_create(parent);
    lv_image_set_src(image, item.icon);
    lv_obj_set_style_image_recolor(image, color, 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    return;
  }
  const char* glyph = get_tab_glyph_icon(item.glyph);
  if (glyph != nullptr) internal::make_sized_icon(parent, glyph, &font_icon_tab, kTabIconPx, color);
}

}  // namespace

lv_obj_t* make_tab_bar(lv_obj_t* parent, std::span<const TabItem> items, int32_t selected) {
  lv_obj_t* bar = internal::make_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), size(Size::bar));
  tags::tag(bar, tags::Kind::widget);
  lv_obj_set_style_bg_color(bar, kColorBackground, 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);

  for (size_t index = 0; index < items.size(); ++index) {
    const TabItem& item = items[index];
    const bool is_selected = static_cast<int32_t>(index) == selected;
    const Tone tone = is_selected ? Tone::accent : Tone::quiet;  // accent_text, secondary_label
    const lv_color_t color = text_color(Role::label, tone);

    lv_obj_t* tab = internal::make_box(bar);
    lv_obj_set_height(tab, LV_PCT(100));
    lv_obj_set_width(tab, 0);
    lv_obj_set_flex_grow(tab, 1);
    // Each tab draws its own top edge: 2 px accent when selected, 1 px separator otherwise.
    lv_obj_set_style_border_side(tab, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(tab, is_selected ? kSpace2 : kSeparatorPx, 0);
    lv_obj_set_style_border_color(tab, is_selected ? kColorAccent : kColorSeparator, 0);
    lv_obj_set_style_bg_color(tab, kColorAccentFill, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_pad_row(tab, gap(Gap::tight), 0);
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tab, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tags::tag(tab, tags::Kind::widget).is_centred = true;  // the icon and its name centred (owner 2026-12-09)

    make_tab_icon(tab, item, color);
    lv_obj_t* text = make_bilingual_label(tab, item.label, Role::label, tone);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    internal::set_bilingual_tones(text, tone, tone);
    internal::set_on_tap(tab, item.on_tap);
  }
  return bar;
}

}  // namespace ui_kit
