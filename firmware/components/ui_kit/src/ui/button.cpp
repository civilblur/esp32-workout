// make_button: filled, plain or destructive.
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// What a button looks like in one state: outline, words and the fill behind them.
struct ButtonLook {
  lv_color_t outline;
  lv_color_t words;
  lv_color_t fill;
  bool has_fill;
};

ButtonLook get_look(ButtonStyle style, bool is_enabled) {
  if (!is_enabled) return {kColorOff, kColorSecondaryLabel, kColorBackground, false};  // dim words on the outline
  switch (style) {
    case ButtonStyle::filled: return {kColorAccent, kColorAccentText, kColorAccentFill, true};
    case ButtonStyle::plain: return {kColorSeparator, kColorLabel, kColorBackground, false};
    case ButtonStyle::destructive: return {kColorWarn, kColorWarn, kColorBackground, false};
  }
  return {kColorSeparator, kColorLabel, kColorBackground, false};
}

void apply_look(lv_obj_t* button, const ButtonLook& look) {
  lv_obj_set_style_border_color(button, look.outline, 0);
  lv_obj_set_style_bg_color(button, look.fill, 0);
  lv_obj_set_style_bg_opa(button, look.has_fill ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_t* first = lv_obj_get_child(button, 0);  // the words, or the line of icon and words
  const tags::Tag* tag = tags::get_tag(first);
  const bool has_icon = tag != nullptr && !tag->is_column;  // the icon line is a row, the words a column
  if (has_icon) lv_obj_set_style_text_color(lv_obj_get_child(first, 0), look.words, 0);
  internal::set_bilingual_colors(has_icon ? lv_obj_get_child(first, 1) : first, look.words, look.words);
}

}  // namespace

lv_obj_t* make_button(lv_obj_t* parent, const BilingualText& text, ButtonStyle style, std::function<void()> on_tap,
                      const char* icon) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_width(button, LV_PCT(100));
  lv_obj_set_height(button, kButtonHeight);
  lv_obj_set_style_radius(button, kRadius, 0);
  lv_obj_set_style_border_width(button, kSeparatorPx, 0);
  lv_obj_set_style_pad_hor(button, kSpace16, 0);
  lv_obj_set_style_pad_ver(button, 0, 0);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_bg_color(button, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_user_data(button, reinterpret_cast<void*>(static_cast<intptr_t>(style)));  // set_button_enabled's

  lv_obj_t* holder = button;
  if (icon != nullptr) {
    // The icon and the words side by side, centred as one.
    holder = line(button, Gap::icon_text);
    ui_kit::icon(holder, icon, Role::button);
  }
  lv_obj_t* label = make_bilingual_label(holder, text, Role::button);
  if (icon != nullptr) internal::fit_bilingual_to_text(label);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);

  apply_look(button, get_look(style, true));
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
  const auto style = static_cast<ButtonStyle>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
  apply_look(button, get_look(style, is_enabled));  // disabled: the off outline and dim words, in every style
  if (is_enabled) {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
  }
}

}  // namespace ui_kit
