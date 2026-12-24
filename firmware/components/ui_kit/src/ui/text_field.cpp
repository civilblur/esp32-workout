// make_text_field: one line of typed text, the placeholder while empty.
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// Children of the field, in this order.
enum FieldChild : int32_t { kTextarea, kPlaceholder };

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

lv_obj_t* make_text_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                          std::function<void()> on_tap) {
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_width(field, LV_PCT(100));
  lv_obj_set_style_bg_color(field, kColorBackground, 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  tags::tag(field, tags::Kind::widget);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* textarea = internal::make_field_textarea(field, text);
  internal::style_field(field, textarea);

  lv_obj_t* hint = make_bilingual_label(field, placeholder, Role::item, Tone::quiet);
  lv_obj_add_flag(hint, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_width(hint, LV_PCT(80));
  lv_obj_align(hint, LV_ALIGN_LEFT_MID, internal::kCursorPx, 0);  // where the text starts
  internal::set_bilingual_colors(hint, kColorSecondaryLabel, kColorSecondaryLabel);

  show_placeholder_when_empty(field);
  internal::on_event(textarea, LV_EVENT_VALUE_CHANGED, [field](lv_event_t*) { show_placeholder_when_empty(field); });
  if (on_tap) {
    lv_obj_remove_flag(textarea, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(field, kColorAccentFill, LV_STATE_PRESSED);
    internal::set_on_tap(field, std::move(on_tap));
  }
  return field;
}

lv_obj_t* get_text_field_textarea(lv_obj_t* field) { return lv_obj_get_child(field, kTextarea); }

void set_field_error(lv_obj_t* field, bool has_error) {
  lv_obj_set_style_border_color(field, has_error ? kColorWarn : kColorSeparator, 0);
  lv_obj_set_style_border_color(field, has_error ? kColorWarn : kColorAccent, LV_STATE_FOCUSED);
}

}  // namespace ui_kit
