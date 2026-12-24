// make_search_field: magnifier, text, clear button; the placeholder while empty. make_place_field: the same with its
// label where the magnifier is.
#include <algorithm>
#include <array>
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kBilingualHeight = kSpace64;
constexpr int32_t kPadLeft = kSpace12;
constexpr int32_t kIconPx = 20;
constexpr int32_t kLensPx = 14;
constexpr int32_t kStrokePx = 2;
constexpr int32_t kClearDotPx = 24;  // the icon font's box: the cross is scaled down inside it

// Children of the field, in this order.
enum FieldChild : int32_t { kIcon, kTextarea, kClear, kPlaceholder };

void make_magnifier(lv_obj_t* field) {
  lv_obj_t* icon = internal::make_box(field);
  lv_obj_set_size(icon, kIconPx, kIconPx);
  tags::tag(icon, tags::Kind::icon).icon_px = kIconPx;
  lv_obj_t* lens = internal::make_box(icon);
  lv_obj_set_size(lens, kLensPx, kLensPx);
  lv_obj_set_style_radius(lens, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(lens, kStrokePx, 0);
  lv_obj_set_style_border_color(lens, kColorSecondaryLabel, 0);
  static constexpr std::array<lv_point_precise_t, 2> kHandle{{{kLensPx - 2, kLensPx - 2}, {kIconPx - 2, kIconPx - 2}}};
  lv_obj_t* handle = lv_line_create(icon);
  lv_line_set_points(handle, kHandle.data(), kHandle.size());
  lv_obj_set_style_line_width(handle, kStrokePx + 1, 0);
  lv_obj_set_style_line_rounded(handle, true, 0);
  lv_obj_set_style_line_color(handle, kColorSecondaryLabel, 0);
}

// The clear button: a grey dot with an x, in a kMinTouchPx-wide touch area.
lv_obj_t* make_clear_button(lv_obj_t* field, lv_obj_t* textarea, std::function<void()> on_clear) {
  lv_obj_t* area = internal::make_box(field);
  lv_obj_set_size(area, size(Size::touch), LV_PCT(100));
  tags::tag(area, tags::Kind::widget);
  lv_obj_t* dot = internal::make_box(area);
  lv_obj_set_size(dot, kClearDotPx, kClearDotPx);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, kColorSecondaryLabel, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_center(dot);
  lv_obj_t* cross = internal::make_sized_icon(dot, kIconClose, &font_icon, kClearDotPx, kColorGroupedBackground);
  lv_obj_set_style_transform_scale(cross, 180, 0);  // the cross a little smaller than the dot
  lv_obj_set_style_transform_pivot_x(cross, kClearDotPx / 2, 0);
  lv_obj_set_style_transform_pivot_y(cross, kClearDotPx / 2, 0);
  internal::set_on_tap(area, [textarea, on_clear = std::move(on_clear)] {
    lv_textarea_set_text(textarea, "");
    if (on_clear) on_clear();
  });
  return area;
}

void set_hidden(lv_obj_t* obj, bool is_hidden) {
  if (is_hidden) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

void show_text_or_placeholder(lv_obj_t* field) {
  const bool is_empty = *lv_textarea_get_text(lv_obj_get_child(field, kTextarea)) == '\0';
  set_hidden(lv_obj_get_child(field, kClear), is_empty);
  set_hidden(lv_obj_get_child(field, kPlaceholder), !is_empty);
}

// The field's box: a flex row on kColorGroupedBackground, Size::touch tall (kBilingualHeight with two-line words).
lv_obj_t* make_field_box(lv_obj_t* parent, bool has_two_lines) {
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_size(field, LV_PCT(100), has_two_lines ? kBilingualHeight : size(Size::touch));
  lv_obj_set_style_bg_color(field, kColorGroupedBackground, 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(field, kRadius, 0);
  tags::tag(field, tags::Kind::widget);
  lv_obj_set_style_pad_left(field, kPadLeft, 0);
  lv_obj_set_style_pad_column(field, gap(Gap::icon_text), 0);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return field;
}

// After the first child (the magnifier or the label): the text area, the clear button and the placeholder, floating
// where the text starts (x from the field's content edge).
lv_obj_t* add_field_text(lv_obj_t* field, std::string_view text, const BilingualText& placeholder,
                         std::function<void()> on_clear, int32_t placeholder_x) {
  lv_obj_t* textarea = internal::make_field_textarea(field, text);
  make_clear_button(field, textarea, std::move(on_clear));
  lv_obj_t* hint = make_bilingual_label(field, placeholder, Role::body, Tone::quiet);
  lv_obj_add_flag(hint, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_width(hint, LV_PCT(80));
  lv_obj_align(hint, LV_ALIGN_LEFT_MID, placeholder_x, 0);
  internal::set_bilingual_colors(hint, kColorSecondaryLabel, kColorSecondaryLabel);
  show_text_or_placeholder(field);
  internal::on_event(textarea, LV_EVENT_VALUE_CHANGED, [field](lv_event_t*) { show_text_or_placeholder(field); });
  return hint;
}

}  // namespace

lv_obj_t* make_search_field(lv_obj_t* parent, std::string_view text, const BilingualText& placeholder,
                            std::function<void()> on_clear) {
  lv_obj_t* field = make_field_box(parent, !placeholder.secondary.empty());
  make_magnifier(field);
  add_field_text(field, text, placeholder, std::move(on_clear),
                 kIconPx + gap(Gap::icon_text) + internal::kCursorPx);  // where text starts
  return field;
}

lv_obj_t* make_place_field(lv_obj_t* parent, const BilingualText& label, std::string_view text,
                           const BilingualText& hint, std::function<void()> on_clear) {
  lv_obj_t* field = make_field_box(parent, !label.secondary.empty() || !hint.secondary.empty());
  lv_obj_t* label_text = make_bilingual_label(field, label, Role::body, Tone::quiet);
  internal::fit_bilingual_to_text(label_text);  // as wide as it reads: the typed text follows it
  lv_obj_t* hint_text = add_field_text(field, text, hint, std::move(on_clear), 0);
  // The hint starts where the typed text does: after the label, its gap and the cursor's room, and ends at the
  // field's edge. Placed again whenever the label or the field changes size (both known once laid out).
  const auto place_hint = [field, label_text, hint_text](lv_event_t*) {
    const int32_t x = lv_obj_get_width(label_text) + gap(Gap::icon_text) + internal::kCursorPx;
    const int32_t width = std::max<int32_t>(0, lv_obj_get_content_width(field) - x);
    if (lv_obj_get_style_x(hint_text, LV_PART_MAIN) != x) lv_obj_align(hint_text, LV_ALIGN_LEFT_MID, x, 0);
    if (lv_obj_get_style_width(hint_text, LV_PART_MAIN) != width) lv_obj_set_width(hint_text, width);
  };
  internal::on_event(label_text, LV_EVENT_SIZE_CHANGED, place_hint);
  internal::on_event(field, LV_EVENT_SIZE_CHANGED, place_hint);
  return field;
}

lv_obj_t* get_search_field_textarea(lv_obj_t* field) { return lv_obj_get_child(field, kTextarea); }

}  // namespace ui_kit
