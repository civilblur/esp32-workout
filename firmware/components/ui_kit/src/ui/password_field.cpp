// make_password_field: the typed text as dots, the placeholder while empty, a "Visa" button at the right.
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kBilingualHeight = kSpace64;
constexpr int32_t kPadLeft = kSpace12;

// Children of the field, in this order.
enum FieldChild : int32_t { kTextarea, kShowButton, kPlaceholder };

void show_placeholder_when_empty(lv_obj_t* field) {
  const bool is_empty = *lv_textarea_get_text(lv_obj_get_child(field, kTextarea)) == '\0';
  lv_obj_t* placeholder = lv_obj_get_child(field, kPlaceholder);
  if (is_empty) {
    lv_obj_remove_flag(placeholder, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(placeholder, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace

lv_obj_t* make_password_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                              const BilingualText& show_label, const BilingualText& hide_label, bool is_shown,
                              std::function<void(bool)> on_show) {
  const bool is_bilingual = !placeholder.secondary.empty() || !show_label.secondary.empty();
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_size(field, LV_PCT(100), is_bilingual ? kBilingualHeight : size(Size::touch));
  lv_obj_set_style_bg_color(field, kColorGroupedBackground, 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(field, kRadius, 0);
  tags::tag(field, tags::Kind::widget);
  lv_obj_set_style_pad_left(field, kPadLeft, 0);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* textarea = internal::make_field_textarea(field, "");
  lv_textarea_set_password_show_time(textarea, 0);
  lv_textarea_set_password_bullet(textarea, "•");  // •
  lv_textarea_set_password_mode(textarea, !is_shown);
  lv_textarea_set_text(textarea, std::string(text).c_str());

  // "Visa" / "Dölj": plain blue text in a touch area as tall as the field.
  lv_obj_t* button = internal::make_box(field);
  lv_obj_set_height(button, LV_PCT(100));
  lv_obj_set_style_min_width(button, size(Size::touch), 0);
  lv_obj_set_style_pad_hor(button, inset(Inset::screen), 0);
  tags::tag(button, tags::Kind::widget);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_opa(button, LV_OPA_40, LV_STATE_PRESSED);
  lv_obj_t* label = make_bilingual_label(button, is_shown ? hide_label : show_label, Role::button);
  internal::fit_bilingual_to_text(label);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  internal::set_on_tap(button, [textarea, label, show_label, hide_label, on_show] {
    const bool now_shown = lv_textarea_get_password_mode(textarea);
    lv_textarea_set_password_mode(textarea, !now_shown);
    const BilingualText& words = now_shown ? hide_label : show_label;
    lv_label_set_text(lv_obj_get_child(label, 0), words.primary.c_str());
    if (lv_obj_t* second = lv_obj_get_child(label, 1)) lv_label_set_text(second, words.secondary.c_str());
    if (on_show) on_show(now_shown);  // now_shown: the text was dots, so it is shown now
  });

  lv_obj_t* hint = make_bilingual_label(field, placeholder, Role::body, Tone::quiet);
  lv_obj_add_flag(hint, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_width(hint, LV_PCT(60));
  lv_obj_align(hint, LV_ALIGN_LEFT_MID, internal::kCursorPx, 0);  // where the text starts
  internal::set_bilingual_colors(hint, kColorSecondaryLabel, kColorSecondaryLabel);

  show_placeholder_when_empty(field);
  internal::on_event(textarea, LV_EVENT_VALUE_CHANGED, [field](lv_event_t*) { show_placeholder_when_empty(field); });
  return field;
}

lv_obj_t* get_password_field_textarea(lv_obj_t* field) { return lv_obj_get_child(field, kTextarea); }

}  // namespace ui_kit
