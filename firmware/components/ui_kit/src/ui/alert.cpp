// make_alert: iOS alert over a dimmed screen.
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kAlertWidth = 360;
constexpr int32_t kAlertRadius = 14;
constexpr int32_t kTextPad = kSpace24;
constexpr lv_opa_t kDimOpa = LV_OPA_60;

lv_color_t get_button_color(ButtonStyle style) {
  switch (style) {
    case ButtonStyle::destructive:
      return kColorRed;
    case ButtonStyle::filled:
    case ButtonStyle::plain:
      return kColorAccent;
  }
  return kColorAccent;
}

void add_alert_button(lv_obj_t* box, const AlertButton& button) {
  lv_obj_t* row = internal::make_box(box);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_style_min_height(row, button.text.secondary.empty() ? size(Size::row) : size(Size::row_two_line), 0);
  lv_obj_set_style_pad_ver(row, 0, 0);
  lv_obj_set_style_pad_hor(row, inset(Inset::card), 0);
  tags::tag(row, tags::Kind::widget).is_centred = true;
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_bg_color(row, kColorSelectedFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  internal::add_top_separator(row, 0);
  lv_obj_t* label = make_bilingual_label(row, button.text, button.style == ButtonStyle::filled ? Role::title : Role::button);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  internal::set_bilingual_colors(label, get_button_color(button.style), kColorSecondaryLabel);
  internal::set_on_tap(row, button.on_tap);
}

}  // namespace

lv_obj_t* make_alert(lv_obj_t* screen, const BilingualText& title, const BilingualText& message,
                     std::span<const AlertButton> buttons) {
  lv_obj_t* dim = internal::make_box(screen);
  lv_obj_add_flag(dim, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE));  // takes every tap
  lv_obj_set_size(dim, LV_PCT(100), LV_PCT(100));
  tags::tag(dim, tags::Kind::widget);
  lv_obj_set_style_bg_color(dim, kColorBackground, 0);
  lv_obj_set_style_bg_opa(dim, kDimOpa, 0);

  lv_obj_t* box = internal::make_box(dim);
  lv_obj_set_width(box, kAlertWidth);
  lv_obj_center(box);
  lv_obj_set_style_bg_color(box, kColorPressed, 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(box, kAlertRadius, 0);
  lv_obj_set_style_clip_corner(box, true, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  tags::tag(box, tags::Kind::widget);

  lv_obj_t* texts = stack(box, Gap::in_group);
  lv_obj_set_style_pad_all(texts, kTextPad, 0);
  lv_obj_t* heading = make_paragraph(texts, title, Role::title);
  lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
  if (!message.primary.empty()) {  // a title alone (the save failed alert) has no message line
    lv_obj_t* body = make_paragraph(texts, message, Role::body);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
  }

  for (const AlertButton& button : buttons) add_alert_button(box, button);
  return dim;
}

}  // namespace ui_kit
