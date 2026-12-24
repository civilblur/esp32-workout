// make_button: filled, plain or destructive.
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {
constexpr uint8_t kPressedDarken = LV_OPA_30;
}  // namespace

lv_obj_t* make_button(lv_obj_t* parent, const BilingualText& text, ButtonStyle style, std::function<void()> on_tap,
                      const char* icon) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_width(button, LV_PCT(100));
  lv_obj_set_style_min_height(button, text.secondary.empty() ? size(Size::row) : size(Size::row_two_line), 0);
  lv_obj_set_style_radius(button, kRadius, 0);
  lv_obj_set_style_pad_hor(button, inset(Inset::card), 0);
  lv_obj_set_style_pad_ver(button, 0, 0);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);

  lv_obj_t* holder = button;
  lv_obj_t* glyph = nullptr;
  if (icon != nullptr) {
    // The icon and the words side by side, centred as one.
    holder = line(button, Gap::icon_text);
    glyph = ui_kit::icon(holder, icon, Role::button);
  }
  lv_obj_t* label = make_bilingual_label(holder, text, Role::button);
  if (icon != nullptr) internal::fit_bilingual_to_text(label);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);

  switch (style) {
    case ButtonStyle::filled:
      lv_obj_set_style_bg_color(button, kColorAccent, 0);
      lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(button, lv_color_darken(kColorAccent, kPressedDarken), LV_STATE_PRESSED);
      internal::set_bilingual_colors(label, kColorOnFill, kColorOnFill, internal::kSecondaryOnColorOpa);
      if (glyph != nullptr) lv_obj_set_style_text_color(glyph, kColorOnFill, 0);
      break;
    case ButtonStyle::plain:
      lv_obj_set_style_bg_color(button, kColorPressed, LV_STATE_PRESSED);
      internal::set_bilingual_colors(label, kColorAccent, kColorSecondaryLabel);
      if (glyph != nullptr) lv_obj_set_style_text_color(glyph, kColorAccent, 0);
      break;
    case ButtonStyle::destructive:
      lv_obj_set_style_bg_color(button, kColorGroupedBackground, 0);
      lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(button, kColorPressed, LV_STATE_PRESSED);
      internal::set_bilingual_colors(label, kColorWarn, kColorSecondaryLabel);
      if (glyph != nullptr) lv_obj_set_style_text_color(glyph, kColorWarn, 0);
      break;
  }
  internal::set_on_tap(button, std::move(on_tap));
  return button;
}

void place_in_bar(lv_obj_t* obj, BarPlace place) {
  lv_obj_add_flag(obj, LV_OBJ_FLAG_FLOATING);
  lv_obj_align(obj, place == BarPlace::middle ? LV_ALIGN_CENTER : LV_ALIGN_RIGHT_MID, 0, 0);
}

lv_obj_t* make_bar_button(lv_obj_t* parent, std::string_view text, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, LV_SIZE_CONTENT, size(Size::status_bar));
  lv_obj_set_style_radius(button, kRadius, 0);
  lv_obj_set_style_pad_hor(button, gap(Gap::in_line), 0);
  lv_obj_set_style_pad_ver(button, 0, 0);
  tags::tag(button, tags::Kind::widget);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_bg_color(button, kColorPressed, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  ui_kit::text(button, Role::button, text, Tone::accent);
  // The bar's line is shorter than a finger: the touch area reaches Size::touch below it, into the bar's own gap to the
  // content (the parent must hold it: LVGL hit-tests a child only inside its parent).
  lv_obj_set_ext_click_area(button, size(Size::touch) - size(Size::status_bar));
  internal::set_on_tap(button, std::move(on_tap));
  return button;
}

void set_button_enabled(lv_obj_t* button, bool is_enabled) {
  lv_obj_t* label = lv_obj_get_child(button, 0);  // a button without an icon: its words are its first child
  // A filled button keeps its fill: grey (kColorFill) with tertiary words while disabled, as iOS greys a main button.
  const bool is_filled = lv_obj_get_style_bg_opa(button, LV_PART_MAIN) == LV_OPA_COVER &&
                         (lv_color_eq(lv_obj_get_style_bg_color(button, LV_PART_MAIN), kColorAccent) ||
                          lv_color_eq(lv_obj_get_style_bg_color(button, LV_PART_MAIN), kColorFill));
  if (is_filled) {
    lv_obj_set_style_bg_color(button, is_enabled ? kColorAccent : kColorFill, 0);
    if (is_enabled) {
      lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
      internal::set_bilingual_colors(label, kColorOnFill, kColorOnFill, internal::kSecondaryOnColorOpa);
    } else {
      lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
      internal::set_bilingual_colors(label, kColorTertiaryLabel, kColorTertiaryLabel);
    }
    return;
  }
  if (is_enabled) {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    internal::set_bilingual_colors(label, kColorAccent, kColorSecondaryLabel);
  } else {
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
    internal::set_bilingual_colors(label, kColorTertiaryLabel, kColorTertiaryLabel);
  }
}

}  // namespace ui_kit
