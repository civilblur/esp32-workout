// make_button: filled, plain, destructive or quiet.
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
    case ButtonStyle::quiet: return {kColorSeparator, kColorSecondaryLabel, kColorBackground, false};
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

// The finger is on the button: a filled one turns into an accent ground with background words (its own fill is
// already accent_fill, the other styles' pressed colour). Lifted: its look again, enabled or not by now.
void show_pressed(lv_obj_t* button, bool is_pressed) {
  const auto style = static_cast<ButtonStyle>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
  const bool is_latched = lv_obj_has_state(button, LV_STATE_CHECKED);
  const bool is_enabled = lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE);
  // A latched button is outlined in the on look: accent outline and words, no fill, so it never reads as the
  // screen's one filled action (the routine editor's DONE beside SAVE).
  ButtonLook look = is_latched && is_enabled ? ButtonLook{kColorAccent, kColorAccentText, kColorBackground, false}
                                             : get_look(style, is_enabled);
  if (is_pressed && style == ButtonStyle::filled) look.words = kColorBackground;
  apply_look(button, look);
}

}  // namespace

lv_obj_t* make_button(lv_obj_t* parent, const BilingualText& text, ButtonStyle style, std::function<void()> on_tap,
                      const char* icon, bool is_content_width) {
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
  lv_obj_set_style_bg_color(button, style == ButtonStyle::filled ? kColorAccent : kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_user_data(button, reinterpret_cast<void*>(static_cast<intptr_t>(style)));  // set_button_enabled's

  lv_obj_t* holder = button;
  if (icon != nullptr) {
    // The icon and the words side by side, centred as one.
    holder = line(button, Gap::icon_text);
    // Centred in its own box, so it shares its middle with the words; apply_look gives it their colour.
    internal::make_medium_icon(holder, icon, kColorLabel);
  }
  lv_obj_t* label = make_bilingual_label(holder, text, Role::button);
  if (icon != nullptr) internal::fit_bilingual_to_text(label);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);

  if (is_content_width) {
    const int32_t icon_px = icon != nullptr ? size(Size::icon) + gap(Gap::icon_text) : 0;
    lv_obj_set_width(button, text_width(Role::button, text.primary) + icon_px + 2 * (gap(Gap::columns) + kSeparatorPx));
  }

  apply_look(button, get_look(style, true));
  internal::set_on_enabled_tap(button, std::move(on_tap));
  internal::on_pressed_change(button, [button](bool is_pressed) { show_pressed(button, is_pressed); });
  return button;
}

void place_in_bar(lv_obj_t* obj, BarPlace place) {
  lv_obj_add_flag(obj, LV_OBJ_FLAG_FLOATING);
  lv_obj_align(obj, place == BarPlace::middle ? LV_ALIGN_CENTER : LV_ALIGN_RIGHT_MID, 0, 0);
}

void set_button_enabled(lv_obj_t* button, bool is_enabled) {
  const auto style = static_cast<ButtonStyle>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(button)));
  apply_look(button, get_look(style, is_enabled));  // disabled: the off outline and dim words, in every style
  if (is_enabled) {
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    if (lv_obj_has_state(button, LV_STATE_PRESSED)) show_pressed(button, true);  // held: stays so
  } else {
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_state(button, LV_STATE_PRESSED);  // disabled under the finger
  }
}

void set_button_latched(lv_obj_t* button, bool is_latched) {
  lv_obj_set_state(button, LV_STATE_CHECKED, is_latched);
  show_pressed(button, false);
}

}  // namespace ui_kit
