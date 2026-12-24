#include "widget_internal.h"

#include <array>
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/tokens.h"

namespace ui_kit::internal {

lv_color_t get_backdrop_color(lv_obj_t* obj) {
  for (lv_obj_t* at = obj; at != nullptr; at = lv_obj_get_parent(at)) {
    if (lv_obj_get_style_bg_opa(at, LV_PART_MAIN) == LV_OPA_COVER) return lv_obj_get_style_bg_color(at, LV_PART_MAIN);
  }
  return kColorBackground;
}

lv_obj_t* make_field_textarea(lv_obj_t* field, std::string_view text) {
  lv_obj_t* textarea = lv_textarea_create(field);
  lv_obj_remove_style_all(textarea);
  lv_textarea_set_one_line(textarea, true);
  lv_obj_set_flex_grow(textarea, 1);
  lv_obj_set_style_text_font(textarea, &font_item, 0);
  lv_obj_set_style_text_color(textarea, kColorLabel, 0);
  // LVGL draws the cursor's left border kCursorPx left of the letter it stands before: at the start of the text that
  // is outside the text area, where it was cut off (an empty field showed no cursor). The padding keeps it inside.
  lv_obj_set_style_pad_left(textarea, kCursorPx, 0);
  lv_obj_set_style_border_side(textarea, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
  lv_obj_set_style_border_width(textarea, kCursorPx, LV_PART_CURSOR);
  lv_obj_set_style_border_color(textarea, kColorAccent, LV_PART_CURSOR);
  lv_obj_set_style_anim_duration(textarea, kCursorBlinkMs, LV_PART_CURSOR);
  lv_obj_set_style_opa(textarea, LV_OPA_TRANSP, LV_PART_CURSOR);
  lv_obj_set_style_opa(textarea, LV_OPA_COVER, static_cast<lv_style_selector_t>(LV_PART_CURSOR) | LV_STATE_FOCUSED);
  lv_obj_set_scrollbar_mode(textarea, LV_SCROLLBAR_MODE_OFF);
  lv_obj_remove_flag(textarea, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS));
  lv_textarea_set_text(textarea, std::string(text).c_str());
  return textarea;
}

lv_obj_t* make_box(lv_obj_t* parent) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE |
                                                     LV_OBJ_FLAG_CLICK_FOCUSABLE));
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  return box;
}

void on_event(lv_obj_t* obj, lv_event_code_t code, std::function<void(lv_event_t*)> handler) {
  auto* stored = new std::function<void(lv_event_t*)>(std::move(handler));
  lv_obj_add_event_cb(
      obj, [](lv_event_t* e) { (*static_cast<std::function<void(lv_event_t*)>*>(lv_event_get_user_data(e)))(e); },
      code, stored);
  lv_obj_add_event_cb(
      obj, [](lv_event_t* e) { delete static_cast<std::function<void(lv_event_t*)>*>(lv_event_get_user_data(e)); },
      LV_EVENT_DELETE, stored);
}

void set_on_tap(lv_obj_t* obj, std::function<void()> on_tap) {
  if (!on_tap) return;
  lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  on_event(obj, LV_EVENT_CLICKED, [on_tap = std::move(on_tap)](lv_event_t*) { on_tap(); });
}

lv_obj_t* make_line_label(lv_obj_t* parent, std::string_view text, Role role, Tone tone) {
  lv_obj_t* label = ui_kit::text(parent, role, text, tone);
  attach_cut(label);  // the one cut, as text_cut's (never LVGL's "...")
  lv_obj_set_size(label, LV_PCT(100), line_box(role));
  return label;
}

lv_obj_t* make_sized_icon(lv_obj_t* parent, const char* glyph, const lv_font_t* font, int32_t box_px, lv_color_t color) {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text_static(label, glyph);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color, 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_size(label, box_px, box_px);
  tags::Tag& tag = tags::tag(label, tags::Kind::icon);
  tag.icon_px = box_px;
  return label;
}

void set_bilingual_colors(lv_obj_t* text, lv_color_t primary, lv_color_t secondary, lv_opa_t secondary_opa) {
  lv_obj_set_style_text_color(lv_obj_get_child(text, 0), primary, 0);
  if (lv_obj_t* second = lv_obj_get_child(text, 1)) {
    lv_obj_set_style_text_color(second, secondary, 0);
    lv_obj_set_style_text_opa(second, secondary_opa, 0);
  }
}

void set_bilingual_tones(lv_obj_t* text, Tone primary, Tone secondary, lv_opa_t secondary_opa) {
  lv_obj_t* first = lv_obj_get_child(text, 0);
  const tags::Tag* tag = tags::get_tag(first);
  const Role role = tag != nullptr ? tag->role : Role::body;
  set_bilingual_colors(text, text_color(role, primary), text_color(Role::caption, secondary), secondary_opa);
}

void fit_bilingual_to_text(lv_obj_t* text) {
  lv_obj_set_width(text, LV_SIZE_CONTENT);
  for (uint32_t index = 0; index < lv_obj_get_child_count(text); ++index) {
    lv_obj_t* line = lv_obj_get_child(text, static_cast<int32_t>(index));
    remove_cut(line);
    lv_obj_set_width(line, LV_SIZE_CONTENT);
  }
}

lv_obj_t* make_chevron(lv_obj_t* parent, bool points_left, int32_t height, int32_t stroke, lv_color_t color) {
  const int32_t half = height / 2;
  const int32_t depth = half;  // iOS chevrons are a right angle
  const int32_t inset = stroke / 2 + 1;
  auto* points = new std::array<lv_point_precise_t, 3>{};
  const int32_t tip_x = points_left ? inset : depth + inset;
  const int32_t open_x = points_left ? depth + inset : inset;
  (*points)[0] = {open_x, inset};
  (*points)[1] = {tip_x, inset + half};
  (*points)[2] = {open_x, inset + 2 * half};
  lv_obj_t* line = lv_line_create(parent);
  lv_line_set_points_mutable(line, points->data(), points->size());
  lv_obj_set_style_line_width(line, stroke, 0);
  lv_obj_set_style_line_color(line, color, 0);
  lv_obj_set_style_line_rounded(line, true, 0);
  constexpr int32_t kLastPointPx = 1;  // a point at x (or y) needs x + 1 px of box to be drawn
  lv_obj_set_size(line, depth + 2 * inset + kLastPointPx, 2 * half + 2 * inset + kLastPointPx);
  tags::tag(line, tags::Kind::icon).icon_px = 2 * half + 2 * inset + kLastPointPx;
  lv_obj_add_event_cb(
      line, [](lv_event_t* e) { delete static_cast<std::array<lv_point_precise_t, 3>*>(lv_event_get_user_data(e)); },
      LV_EVENT_DELETE, points);
  return line;
}

void add_top_separator(lv_obj_t* obj, int32_t inset) {
  on_event(obj, LV_EVENT_DRAW_POST, [inset](lv_event_t* e) {
    lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    lv_area_t coords;
    lv_obj_get_coords(target, &coords);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = kColorSeparator;
    dsc.bg_opa = LV_OPA_COVER;
    const lv_area_t line{coords.x1 + inset, coords.y1, coords.x2, coords.y1 + kSeparatorPx - 1};
    lv_draw_rect(lv_event_get_layer(e), &dsc, &line);
  });
}

}  // namespace ui_kit::internal
