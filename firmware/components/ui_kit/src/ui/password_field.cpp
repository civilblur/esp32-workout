// make_password_field: the typed text as dots, the placeholder while empty, a "Visa" button at the right.
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// Children of the field, in this order.
enum FieldChild : int32_t { kTextarea, kShowButton };

}  // namespace

lv_obj_t* make_password_field(lv_obj_t* parent, std::string_view text, const BilingualText& show_label, const BilingualText& hide_label, bool is_shown,
                              std::function<void(bool)> on_show) {
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_width(field, LV_PCT(100));
  lv_obj_set_style_bg_color(field, kColorBackground, 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  tags::tag(field, tags::Kind::widget);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* textarea = internal::make_field_textarea(field, "");
  lv_textarea_set_password_show_time(textarea, 0);
  lv_textarea_set_password_bullet(textarea, "•");  // •
  lv_textarea_set_password_mode(textarea, !is_shown);
  lv_textarea_set_text(textarea, std::string(text).c_str());
  internal::style_field(field, textarea);
  lv_obj_set_style_pad_right(field, 0, 0);  // the SHOW / HIDE touch area runs to the field's right edge

  // SHOW / HIDE: words only (Role::button, dim), no outline, at the field's right end; a 48 px touch target (the
  // 1 px outline takes 2 px of the field's own 48, the click area gives them back).
  lv_obj_t* button = internal::make_box(field);
  lv_obj_set_height(button, LV_PCT(100));
  lv_obj_set_style_min_width(button, kMinTouchPx, 0);
  lv_obj_set_style_pad_hor(button, kSpace12, 0);
  lv_obj_set_ext_click_area(button, kSeparatorPx);
  tags::tag(button, tags::Kind::widget);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_opa(button, LV_OPA_40, LV_STATE_PRESSED);
  lv_obj_t* label = make_bilingual_label(button, is_shown ? hide_label : show_label, Role::button);
  internal::fit_bilingual_to_text(label);
  internal::set_bilingual_colors(label, kColorSecondaryLabel, kColorSecondaryLabel);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  internal::set_on_tap(button, [textarea, label, show_label, hide_label, on_show] {
    const bool now_shown = lv_textarea_get_password_mode(textarea);
    lv_textarea_set_password_mode(textarea, !now_shown);
    const BilingualText& words = now_shown ? hide_label : show_label;
    ui_kit::set_text(lv_obj_get_child(label, 0), words.primary);
    if (lv_obj_t* second = lv_obj_get_child(label, 1)) ui_kit::set_text(second, words.secondary);
    if (on_show) on_show(now_shown);  // now_shown: the text was dots, so it is shown now
  });

  return field;
}

lv_obj_t* get_password_field_textarea(lv_obj_t* field) { return lv_obj_get_child(field, kTextarea); }

}  // namespace ui_kit
