// make_section_header, make_grouped_list, add_list_row, add_switch_row, add_check_row, add_slider_row and the row
// helpers.
#include <algorithm>
#include <string>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kChevronHeight = 16;
constexpr int32_t kSwitchWidth = 64;
constexpr int32_t kSwitchHeight = 38;
constexpr int32_t kSwitchKnobInset = 3;
constexpr int32_t kSliderTrackPx = 6;
constexpr int32_t kSliderKnobPx = 28;
constexpr int32_t kIconColumnPx = kSpace32;  // a row's icon, centred in a column this wide (iOS Settings)
constexpr int32_t kRowTextPadPx = kSpace12;  // above and below a row's text when it is taller than one line
constexpr const char* kIconColumnKey = "row_icon";
constexpr const char* kSectionHeaderKey = "section_header";
constexpr const char* kTrailingKey = "row_trailing";

// The row's lines, over its full width (the list's x 20..459, no inset): one under it and, on the list's first row,
// one over it, so the group is a ruled block.
void add_row_separator(lv_obj_t* row, bool is_first) {
  internal::on_event(row, LV_EVENT_DRAW_POST, [is_first](lv_event_t* e) {
    lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    lv_area_t coords;
    lv_obj_get_coords(target, &coords);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = kColorSeparator;
    dsc.bg_opa = LV_OPA_COVER;
    const lv_area_t under{coords.x1, coords.y2 - kSeparatorPx + 1, coords.x2, coords.y2};
    lv_draw_rect(lv_event_get_layer(e), &dsc, &under);
    if (is_first) {
      const lv_area_t over{coords.x1, coords.y1, coords.x2, coords.y1 + kSeparatorPx - 1};
      lv_draw_rect(lv_event_get_layer(e), &dsc, &over);
    }
  });
}

// A row of the list: a fixed height for one or two lines (a min height would leave flex centring the children in
// their own content height, so they sat at the top of the row), no side inset and a line under it.
// The title block and everything at the right are centred on the row's middle.
lv_obj_t* make_row(lv_obj_t* list, const BilingualText& title) {
  const bool is_first = lv_obj_get_child_count(list) == 0;
  lv_obj_t* row = line(list, Gap::icon_text);
  lv_obj_set_size(row, LV_PCT(100), title.secondary.empty() ? size(Size::row) : size(Size::row_two_line));
  lv_obj_set_style_pad_hor(row, 0, 0);  // the title starts at the row's left edge, the glyphs end at its right
  lv_obj_set_style_pad_ver(row, 0, 0);  // centred on the row's middle (tools/check_row_centres.py measures it)
  lv_obj_set_style_bg_color(row, kColorPressed, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  add_row_separator(row, is_first);

  lv_obj_t* text = make_bilingual_label(row, title, Role::item);
  lv_obj_set_flex_grow(text, 1);
  return row;
}

// The knob's edge: a hairline in the separator colour all round (the knob is the background colour).
// All round, not a shadow below, so the knob's middle stays the control's middle.
void set_knob_edge(lv_obj_t* control) {
  lv_obj_set_style_border_width(control, kSeparatorPx, LV_PART_KNOB);
  lv_obj_set_style_border_color(control, kColorSeparator, LV_PART_KNOB);
}

lv_obj_t* make_switch(lv_obj_t* row, bool is_on) {
  lv_obj_t* toggle = lv_switch_create(row);
  lv_obj_remove_style_all(toggle);
  lv_obj_remove_flag(toggle, LV_OBJ_FLAG_CLICKABLE);  // the row takes the tap
  lv_obj_set_size(toggle, kSwitchWidth, kSwitchHeight);
  tags::tag(toggle, tags::Kind::widget);
  lv_obj_set_style_radius(toggle, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(toggle, kColorFill, 0);
  lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(toggle, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  const lv_style_selector_t indicator_on = static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED;
  lv_obj_set_style_bg_color(toggle, kColorAccent, indicator_on);
  lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, indicator_on);
  lv_obj_set_style_radius(toggle, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  lv_obj_set_style_bg_color(toggle, kColorOnFill, LV_PART_KNOB);
  lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, LV_PART_KNOB);
  set_knob_edge(toggle);
  lv_obj_set_style_pad_all(toggle, -kSwitchKnobInset, LV_PART_KNOB);
  lv_obj_set_style_anim_duration(toggle, 200, 0);
  if (is_on) lv_obj_add_state(toggle, LV_STATE_CHECKED);
  return toggle;
}

// A page's sections stand Gap::between_sections apart (owner 2026-12-08; the default on every page, owner 2026-12-10).
bool is_section(const lv_obj_t* obj) {
  const tags::Tag* tag = obj != nullptr ? tags::get_tag(obj) : nullptr;
  return tag != nullptr && tag->is_section;
}

void mark_section(lv_obj_t* obj) {
  const tags::Tag* existing = tags::get_tag(obj);
  tags::tag(obj, existing != nullptr ? existing->kind : tags::Kind::widget).is_section = true;
}

lv_obj_t* get_previous(lv_obj_t* obj) {
  const int32_t index = lv_obj_get_index(obj);
  return index > 0 ? lv_obj_get_child(lv_obj_get_parent(obj), index - 1) : nullptr;
}

}  // namespace

lv_obj_t* make_section_header(lv_obj_t* parent, const BilingualText& text) {
  lv_obj_t* header = make_bilingual_label(parent, text, Role::label);
  if (lv_obj_get_index(header) > 0) {
    set_gap_before(header, Gap::between_sections);
  } else {
    // First in its box (a section's own stack, a header row): that box is a section, after another one
    // between_sections apart; up to the page's scrolling column.
    lv_obj_t* child = header;
    for (lv_obj_t* box = parent; box != nullptr && !lv_obj_has_flag(box, LV_OBJ_FLAG_SCROLLABLE) &&
                                 lv_obj_get_index(child) == 0;
         child = box, box = lv_obj_get_parent(box)) {
      mark_section(box);
      if (is_section(get_previous(box))) {
        set_gap_before(box, Gap::between_sections);
        break;
      }
    }
  }
  set_layout_key(header, kSectionHeaderKey);
  return header;
}

lv_obj_t* make_grouped_list(lv_obj_t* parent) {
  // Under a section header: Gap::tight, the header and its block.
  const int32_t count = static_cast<int32_t>(lv_obj_get_child_count(parent));
  lv_obj_t* previous = count > 0 ? lv_obj_get_child(parent, count - 1) : nullptr;
  const tags::Tag* previous_tag = previous != nullptr ? tags::get_tag(previous) : nullptr;
  lv_obj_t* list = stack(parent, Gap::paragraph);
  if (previous_tag != nullptr && previous_tag->layout_key == kSectionHeaderKey) set_gap_before(list, Gap::tight);
  // Straight after another section (no header between): a new section, Gap::between_sections apart.
  if (is_section(previous)) set_gap_before(list, Gap::between_sections);
  mark_section(list);
  lv_obj_add_flag(list, kGroupedListFlag);
  return list;  // no card: no fill, radius, clip or shadow; the rows draw the lines
}

lv_obj_t* make_disclosure(lv_obj_t* parent) {
  return internal::make_chevron(parent, false, kChevronHeight, kColorSecondaryLabel);
}

lv_obj_t* add_list_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool has_chevron,
                       std::function<void()> on_tap) {
  lv_obj_t* row = make_row(list, title);
  if (!value.empty()) {
    // Its own width up to half the row; a longer value ends in "…".
    lv_obj_t* value_label = internal::make_line_label(row, value, Role::body, Tone::quiet);
    lv_obj_set_width(value_label, text_width(Role::body, value) + 1);
    lv_obj_set_style_max_width(value_label, LV_PCT(50), 0);
  }
  if (has_chevron) internal::make_chevron(row, false, kChevronHeight, kColorSecondaryLabel);
  internal::set_on_tap(row, std::move(on_tap));
  return row;
}

lv_obj_t* add_switch_row(lv_obj_t* list, const BilingualText& title, bool is_on, std::function<void(bool)> on_change) {
  lv_obj_t* row = make_row(list, title);
  lv_obj_t* toggle = make_switch(row, is_on);
  internal::set_on_tap(row, [toggle, on_change = std::move(on_change)] {
    const bool now_on = !lv_obj_has_state(toggle, LV_STATE_CHECKED);
    lv_obj_set_state(toggle, LV_STATE_CHECKED, now_on);
    lv_obj_send_event(toggle, LV_EVENT_VALUE_CHANGED, nullptr);  // runs the switch's knob animation
    if (on_change) on_change(now_on);
  });
  return row;
}

bool is_switch_row_on(lv_obj_t* row) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_check_type(child, &lv_switch_class)) return lv_obj_has_state(child, LV_STATE_CHECKED);
  }
  return false;
}

void set_switch_row_enabled(lv_obj_t* row, bool is_enabled) {
  if (is_enabled == lv_obj_has_flag(row, LV_OBJ_FLAG_CLICKABLE)) return;
  if (is_enabled) {
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  }
  // Still a row of the list to the layout check (it measures the rows a list stacks, and an inert row draws no box).
  tags::tag(row, tags::get_tag(row)->kind).is_whole = !is_enabled;
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_check_type(child, &lv_switch_class)) lv_obj_set_style_opa(child, is_enabled ? LV_OPA_COVER : LV_OPA_40, 0);
  }
}

void set_row_enabled(lv_obj_t* row, bool is_enabled) {
  if (is_enabled == lv_obj_has_flag(row, LV_OBJ_FLAG_CLICKABLE)) return;
  if (is_enabled) {
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  }
  tags::tag(row, tags::get_tag(row)->kind).is_whole = !is_enabled;  // as set_switch_row_enabled: still a row to the check
}

void set_row_trailing_text(lv_obj_t* row, std::string_view text) {
  lv_obj_t* trailing = nullptr;
  int32_t title_index = -1;
  const int32_t count = static_cast<int32_t>(lv_obj_get_child_count(row));
  for (int32_t index = 0; index < count; ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    const tags::Tag* tag = tags::get_tag(child);
    if (tag != nullptr && tag->layout_key == kTrailingKey) trailing = child;
    else if (title_index < 0 && lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) title_index = index;
  }
  if (title_index < 0) return;
  if (trailing != nullptr) lv_obj_delete(trailing);
  // The right glyphs and the value are hidden while the text shows, and back when it is empty.
  for (int32_t index = title_index + 1; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    if (text.empty()) lv_obj_remove_flag(child, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
  }
  if (text.empty()) return;
  lv_obj_t* label = internal::make_line_label(row, text, Role::body, Tone::quiet);
  lv_obj_set_width(label, text_width(Role::body, text) + 1);
  lv_obj_set_style_max_width(label, LV_PCT(50), 0);
  set_layout_key(label, kTrailingKey);
}

lv_obj_t* add_check_row(lv_obj_t* list, const BilingualText& title, std::string_view value, bool is_checked,
                        std::function<void()> on_tap) {
  lv_obj_t* row = add_list_row(list, title, value, false, std::move(on_tap));
  lv_obj_t* check = icon(row, kIconCheck, Role::item, Tone::accent);
  if (!is_checked) lv_obj_set_style_text_opa(check, LV_OPA_TRANSP, 0);  // keeps the titles lined up
  return row;
}

namespace {

constexpr int32_t kEndDotPx = kSpace16;
constexpr int32_t kCentreMarkWidthPx = kSliderTrackPx / 2;
constexpr int32_t kCentreMarkOverhangPx = kSpace4;  // above and below the track

lv_color_t get_end_color(SliderEnd end) {
  switch (end) {
    case SliderEnd::warm: return kColorWarn;
    case SliderEnd::cool: return kColorAccent;
    case SliderEnd::tint_green: return kColorAccent;
    case SliderEnd::tint_magenta: return kColorWarn;
  }
  return kColorWarn;
}

// A small colour dot at a slider's end.
void make_end_dot(lv_obj_t* row, SliderEnd end) {
  lv_obj_t* dot = internal::make_box(row);
  lv_obj_set_size(dot, kEndDotPx, kEndDotPx);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, get_end_color(end), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  tags::tag(dot, tags::Kind::widget);
}

// A notch at a value of the slider, drawn before the track so only what sticks out above and below it shows.
void add_value_mark(lv_obj_t* slider, int32_t value, int32_t min, int32_t max) {
  internal::on_event(slider, LV_EVENT_REFR_EXT_DRAW_SIZE,
                     [](lv_event_t* e) { lv_event_set_ext_draw_size(e, kCentreMarkOverhangPx); });
  internal::on_event(slider, LV_EVENT_DRAW_MAIN_BEGIN, [value, min, max](lv_event_t* e) {
    lv_obj_t* target = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    lv_area_t coords;
    lv_obj_get_coords(target, &coords);
    const int32_t middle = coords.x1 + (coords.x2 - coords.x1) * (value - min) / (max - min);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = kColorSecondaryLabel;
    dsc.bg_opa = LV_OPA_COVER;
    const lv_area_t mark{middle - kCentreMarkWidthPx / 2, coords.y1 - kCentreMarkOverhangPx,
                         middle - kCentreMarkWidthPx / 2 + kCentreMarkWidthPx - 1, coords.y2 + kCentreMarkOverhangPx};
    lv_draw_rect(lv_event_get_layer(e), &dsc, &mark);
  });
}

lv_obj_t* make_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                          std::function<void(int32_t)> on_change, const char* low_icon, const char* high_icon,
                          const SliderEnd* low_end, const SliderEnd* high_end, std::optional<int32_t> mark_value,
                          std::function<void(int32_t)> on_release = {}, bool is_inert = false) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // no title
  const bool has_ends = low_end != nullptr && high_end != nullptr;
  const bool has_icons = (low_icon != nullptr && high_icon != nullptr) || has_ends;
  // Without icons the knob's half keeps it inside the row's margin; with them the icons keep a gap's distance.
  lv_obj_set_style_pad_hor(row, has_icons ? inset(Inset::card) : inset(Inset::card) + kSliderKnobPx / 2, 0);
  lv_obj_set_style_pad_column(row, gap(Gap::icon_text) + kSliderKnobPx / 2, 0);
  tags::tag(row, tags::Kind::widget);
  if (has_ends) make_end_dot(row, *low_end);
  else if (has_icons) icon(row, low_icon, Role::body, Tone::quiet);
  lv_obj_t* slider = lv_slider_create(row);
  lv_obj_remove_style_all(slider);
  lv_obj_set_flex_grow(slider, 1);
  lv_obj_set_height(slider, kSliderTrackPx);
  tags::tag(slider, tags::Kind::widget);
  lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(slider, kColorFill, 0);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, kColorAccent, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  lv_obj_set_style_bg_color(slider, kColorOnFill, LV_PART_KNOB);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
  set_knob_edge(slider);
  lv_obj_set_style_pad_all(slider, (kSliderKnobPx - kSliderTrackPx) / 2, LV_PART_KNOB);
  lv_obj_set_ext_click_area(slider, kMinTouchPx / 2);
  if (mark_value) add_value_mark(slider, *mark_value, min, max);
  if (has_ends) lv_obj_set_style_bg_opa(slider, LV_OPA_TRANSP, LV_PART_INDICATOR);  // no fill on a colour bar
  lv_slider_set_range(slider, min, max);
  lv_slider_set_value(slider, value, LV_ANIM_OFF);
  if (on_change) {
    internal::on_event(slider, LV_EVENT_VALUE_CHANGED, [slider, on_change = std::move(on_change)](lv_event_t*) {
      on_change(lv_slider_get_value(slider));
    });
  }
  if (on_release) {  // the value the finger leaves it at
    internal::on_event(slider, LV_EVENT_RELEASED, [slider, on_release = std::move(on_release)](lv_event_t*) {
      on_release(lv_slider_get_value(slider));
    });
  }
  if (has_ends) make_end_dot(row, *high_end);
  else if (has_icons) icon(row, high_icon, Role::body, Tone::quiet);
  if (is_inert) {
    lv_obj_add_state(slider, LV_STATE_DISABLED);
    lv_obj_remove_flag(slider, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_opa(row, LV_OPA_40, 0);
  }
  return row;
}

}  // namespace

lv_obj_t* add_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                         std::function<void(int32_t)> on_change, const char* low_icon, const char* high_icon,
                         std::function<void(int32_t)> on_release) {
  return make_slider_row(list, value, min, max, std::move(on_change), low_icon, high_icon, nullptr, nullptr, std::nullopt,
                         std::move(on_release));
}

lv_obj_t* add_colour_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                                std::function<void(int32_t)> on_change, SliderEnd low_end, SliderEnd high_end,
                                std::optional<int32_t> mark_value, std::function<void(int32_t)> on_release,
                                bool is_inert) {
  return make_slider_row(list, value, min, max, std::move(on_change), nullptr, nullptr, &low_end, &high_end,
                         mark_value, std::move(on_release), is_inert);
}

lv_obj_t* add_row_icon(lv_obj_t* row, const char* glyph, Tone tone) {
  lv_obj_t* column = internal::make_box(row);
  lv_obj_set_width(column, kIconColumnPx);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  set_layout_key(column, kIconColumnKey);
  tags::tag(column, tags::Kind::icon).icon_px = kIconColumnPx;  // the column is the icon's drawn box (spec "List row")
  lv_obj_t* drawn = icon(column, glyph, Role::item, tone);
  lv_obj_move_to_index(column, 0);
  return drawn;
}

void set_row_title_sl_text(lv_obj_t* row) {
  for (int32_t index = 0; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) lv_obj_add_flag(child, kSlTextFlag);  // the title grows
  }
}

lv_obj_t* add_row_value(lv_obj_t* row) {
  // Right after the title (the child that grows), so before the chevron.
  int32_t after = -1;
  for (int32_t index = 0; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    if (lv_obj_get_style_flex_grow(lv_obj_get_child(row, index), LV_PART_MAIN) == 1) after = index;
  }
  lv_obj_t* value = line(row, Gap::tight);
  lv_obj_set_style_max_width(value, LV_PCT(50), 0);
  if (after >= 0) lv_obj_move_to_index(value, after + 1);
  return value;
}

void set_row_title_parts(lv_obj_t* row, std::span<const TextPart> primary, std::span<const TextPart> secondary) {
  // The title is the row's first child that is a bilingual label (a line badge may come before it).
  lv_obj_t* title = nullptr;
  int32_t index = 0;
  for (; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) {
      title = child;
      break;
    }
  }
  if (title == nullptr) return;
  lv_obj_delete(title);
  lv_obj_t* column = stack(row, Gap::paragraph);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_set_width(column, 0);
  lv_obj_move_to_index(column, index);
  text_line(column, Role::item, primary, TextLineWidth::fill);
  if (!secondary.empty()) {
    text_line(column, Role::label, secondary, TextLineWidth::fill);
    lv_obj_set_height(row, size(Size::row_two_line));
  }
}

lv_obj_t* replace_row_title(lv_obj_t* row) {
  int32_t index = 0;
  for (; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) {
      lv_obj_delete(child);
      break;
    }
  }
  lv_obj_t* column = stack(row, Gap::tight);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_set_width(column, 0);
  lv_obj_move_to_index(column, index);
  // The row's height follows the column once the caller has filled it: an even height, so the row has a
  // whole-pixel middle (tools/check_row_centres.py measures it).
  internal::on_event(column, LV_EVENT_SIZE_CHANGED, [row, column](lv_event_t*) {
    const int32_t needed = lv_obj_get_height(column) + 2 * kRowTextPadPx;
    const int32_t height = (std::max(needed, size(Size::row)) + 1) / 2 * 2;
    if (lv_obj_get_height(row) != height) lv_obj_set_height(row, height);
  });
  return column;
}

void set_row_icon_beside_first_line(lv_obj_t* row) {
  lv_obj_t* icon_column = nullptr;
  lv_obj_t* title = nullptr;
  for (int32_t index = 0; index < static_cast<int32_t>(lv_obj_get_child_count(row)); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, index);
    const tags::Tag* tag = tags::get_tag(child);
    if (tag != nullptr && tag->layout_key == kIconColumnKey) icon_column = child;
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) == 1) title = child;
  }
  if (icon_column == nullptr || title == nullptr) return;
  lv_obj_set_height(icon_column, LV_PCT(100));
  lv_obj_set_flex_align(icon_column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  // The title column is centred on the row: the icon's middle goes to its first line's middle.
  internal::on_event(row, LV_EVENT_SIZE_CHANGED, [row, icon_column, title](lv_event_t*) {
    lv_obj_t* first = lv_obj_get_child(title, 0);
    lv_obj_t* icon = lv_obj_get_child(icon_column, 0);
    if (first == nullptr || icon == nullptr) return;
    const int32_t top = (lv_obj_get_content_height(row) - lv_obj_get_height(title)) / 2 +
                        (lv_obj_get_height(first) - lv_obj_get_height(icon)) / 2;
    if (lv_obj_get_style_pad_top(icon_column, LV_PART_MAIN) != top) lv_obj_set_style_pad_top(icon_column, top, 0);
  });
}

void set_row_description(lv_obj_t* row, std::string_view description) {
  if (description.empty()) return;
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) != 1) continue;
    paragraph(child, Role::label, description);  // a description is never cut: it wraps
    lv_obj_set_height(child, LV_SIZE_CONTENT);
    // A fixed, even height (so the row has a whole-pixel middle): the title and the wrapped description with
    // 12 px above and below, at least Size::row_two_line.
    lv_obj_update_layout(row);
    const int32_t needed = lv_obj_get_height(child) + 2 * kRowTextPadPx;
    const int32_t height = std::max(needed, size(Size::row_two_line));
    lv_obj_set_height(row, (height + 1) / 2 * 2);
    return;
  }
}

}  // namespace ui_kit
