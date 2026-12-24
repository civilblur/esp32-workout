#include "widget_internal.h"

#include <array>
#include <memory>
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/tokens.h"

namespace ui_kit::internal {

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
  // The caret is 2 x 24 px: the letter's box is the font's line (26 px), the padding trims 1 px at each end.
  lv_obj_set_style_pad_top(textarea, -(kCursorPx + kSpace2 / 2), LV_PART_CURSOR);
  lv_obj_set_style_pad_bottom(textarea, -(kCursorPx + kSpace2 / 2), LV_PART_CURSOR);
  lv_obj_set_style_border_color(textarea, kColorAccent, LV_PART_CURSOR);
  lv_obj_set_style_anim_duration(textarea, kCursorBlinkMs, LV_PART_CURSOR);
  lv_obj_set_style_opa(textarea, LV_OPA_TRANSP, LV_PART_CURSOR);
  lv_obj_set_style_opa(textarea, LV_OPA_COVER, static_cast<lv_style_selector_t>(LV_PART_CURSOR) | LV_STATE_FOCUSED);
  lv_obj_set_scrollbar_mode(textarea, LV_SCROLLBAR_MODE_OFF);
  lv_obj_remove_flag(textarea, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS));
  lv_textarea_set_text(textarea, std::string(text).c_str());
  return textarea;
}

void style_field(lv_obj_t* field, lv_obj_t* textarea) {
  lv_obj_set_height(field, kButtonHeight);
  lv_obj_set_style_radius(field, kRadius, 0);
  lv_obj_set_style_border_width(field, kSeparatorPx, 0);
  lv_obj_set_style_border_color(field, kColorSeparator, 0);
  lv_obj_set_style_border_color(field, kColorAccent, LV_STATE_FOCUSED);
  lv_obj_set_style_pad_hor(field, kSpace12, 0);
  lv_obj_set_style_pad_ver(field, 0, 0);
  on_event(textarea, LV_EVENT_FOCUSED, [field](lv_event_t*) { lv_obj_add_state(field, LV_STATE_FOCUSED); });
  on_event(textarea, LV_EVENT_DEFOCUSED, [field](lv_event_t*) { lv_obj_remove_state(field, LV_STATE_FOCUSED); });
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

void set_on_enabled_tap(lv_obj_t* obj, std::function<void()> on_tap) {
  if (!on_tap) return;
  set_on_tap(obj, [obj, on_tap = std::move(on_tap)] {
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE)) on_tap();
  });
}

void on_pressed_change(lv_obj_t* obj, std::function<void(bool)> on_change) {
  auto shared = std::make_shared<std::function<void(bool)>>(std::move(on_change));
  on_event(obj, LV_EVENT_PRESSED, [shared](lv_event_t*) { (*shared)(true); });
  on_event(obj, LV_EVENT_RELEASED, [shared](lv_event_t*) { (*shared)(false); });
  on_event(obj, LV_EVENT_PRESS_LOST, [shared](lv_event_t*) { (*shared)(false); });
}

namespace {

void delete_hidden(void* obj) { lv_obj_delete(static_cast<lv_obj_t*>(obj)); }

}  // namespace

void delete_later(lv_obj_t* cover) {
  if (lv_obj_has_flag(cover, LV_OBJ_FLAG_HIDDEN)) return;  // already on its way
  lv_obj_add_flag(cover, LV_OBJ_FLAG_HIDDEN);
  lv_async_call(delete_hidden, cover);
}

lv_obj_t* make_cover(lv_obj_t* screen) {
  lv_obj_t* cover = make_box(screen);
  lv_obj_add_flag(cover, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_size(cover, LV_PCT(100), LV_PCT(100));
  lv_obj_set_align(cover, LV_ALIGN_TOP_LEFT);
  tags::tag(cover, tags::Kind::widget);
  lv_obj_add_event_cb(
      cover, [](lv_event_t* e) { lv_async_call_cancel(delete_hidden, lv_event_get_current_target(e)); },
      LV_EVENT_DELETE, nullptr);
  return cover;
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

lv_obj_t* make_medium_icon(lv_obj_t* parent, const char* glyph, lv_color_t color) {
  lv_obj_t* label = make_sized_icon(parent, glyph, &font_icon_tab, kMediumIconPx, color);
  lv_obj_set_style_pad_top(label, (kMediumIconPx - font_icon_tab.line_height) / 2, 0);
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
  const Role role = tag != nullptr ? tag->role : Role::item;
  set_bilingual_colors(text, text_color(role, primary), text_color(Role::label, secondary), secondary_opa);
}

void fit_bilingual_to_text(lv_obj_t* text) {
  lv_obj_set_width(text, LV_SIZE_CONTENT);
  for (uint32_t index = 0; index < lv_obj_get_child_count(text); ++index) {
    lv_obj_t* line = lv_obj_get_child(text, static_cast<int32_t>(index));
    remove_cut(line);
    lv_obj_set_width(line, LV_SIZE_CONTENT);
  }
}

lv_obj_t* make_chevron(lv_obj_t* parent, bool points_left, int32_t px, lv_color_t color) {
  // A glyph of the outline icon font: 16 px in a list row, 20 px in the header.
  const lv_font_t* font = px >= 20 ? &font_icon_tab : &font_icon_small;
  lv_obj_t* chevron = make_sized_icon(parent, points_left ? kIconChevronLeft : kIconChevronRight, font, px, color);
  // The glyph's line is shorter than its box: centre it in the box, so it shares its centre with the words beside it.
  lv_obj_set_style_pad_top(chevron, (px - font->line_height) / 2, 0);
  return chevron;
}

}  // namespace ui_kit::internal
