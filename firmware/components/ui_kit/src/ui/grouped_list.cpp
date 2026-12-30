// make_section_header, make_grouped_list, add_list_row, add_switch_row, add_check_row, add_slider_row and the row
// helpers.
#include <algorithm>
#include <string>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kChevronHeight = 16;
// The SIBYL switch (LightFollow.dc.html, AutoDim.dc.html): a 1 px outlined 44 x 24 box with a 16 px square knob 4 px
// inside its edge; off, both in the secondary label colour and the knob at the left; on, in the label colour at the
// right. Radius 0 (DESIGN-LANGUAGE). The row takes the tap.
constexpr int32_t kSwitchWidth = 44;
constexpr int32_t kSwitchHeight = 24;
constexpr int32_t kSwitchKnobInset = 4;
// The SIBYL slider (ScreenBrightness.dc.html): a 2 px track in the off colour, filled in the label colour up to a
// 4 x 20 bar knob. Radius 0.
constexpr int32_t kSliderTrackPx = 2;
constexpr int32_t kSliderKnobPx = 20;
constexpr int32_t kSliderKnobWidthPx = 4;
constexpr int32_t kIconColumnPx = kSpace32;  // a row's icon, centred in a column this wide
constexpr int32_t kRowTextPadPx = kSpace12;  // above and below a row's text when it is taller than one line
constexpr const char* kIconColumnKey = "row_icon";
constexpr const char* kSectionHeaderKey = "section_header";
constexpr const char* kTrailingKey = "row_trailing";
constexpr const char* kLabelledValueKey = "labelled_value";
constexpr const char* kLabelledStateKey = "labelled_state";
constexpr const char* kSliderColumnKey = "slider_column";
constexpr int32_t kSliderColumnsRowPx = 64;  // LightFollow.dc.html's slider rows
constexpr int32_t kSliderValuePx = 48;       // a slider column's value slot ("100 %")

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

// Whether the list starts a layer's body.
bool is_layer_list(lv_obj_t* list) {
  return lv_obj_has_flag(lv_obj_get_parent(list), internal::kLayerBodyFlag) && lv_obj_get_index(list) == 0;
}

// A row of the list: a fixed height for one or two lines (a min height would leave flex centring the children in
// their own content height, so they sat at the top of the row), no side inset and a line under it.
// The title block and everything at the right are centred on the row's middle.
lv_obj_t* make_row(lv_obj_t* list, const BilingualText& title) {
  // Not under a layer's header: its line is already there.
  const bool is_first = lv_obj_get_child_count(list) == 0 && !is_layer_list(list);
  lv_obj_t* row = line(list, Gap::icon_text);
  lv_obj_set_size(row, LV_PCT(100), title.secondary.empty() ? size(Size::row) : size(Size::row_two_line));
  // The title starts at the row's left edge, the glyphs end at its right; a layer's row spans the frame, inset inside.
  lv_obj_set_style_pad_hor(row, is_layer_list(list) ? kSpace16 : 0, 0);
  lv_obj_set_style_pad_ver(row, 0, 0);  // centred on the row's middle (tools/check_row_centres.py measures it)
  lv_obj_set_style_bg_color(row, kColorPressed, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
  add_row_separator(row, is_first);

  lv_obj_t* text = make_bilingual_label(row, title, Role::item);
  lv_obj_set_flex_grow(text, 1);
  return row;
}

lv_obj_t* make_switch(lv_obj_t* row, bool is_on) {
  lv_obj_t* toggle = lv_switch_create(row);
  lv_obj_remove_style_all(toggle);
  lv_obj_remove_flag(toggle, LV_OBJ_FLAG_CLICKABLE);  // the row takes the tap
  lv_obj_set_size(toggle, kSwitchWidth, kSwitchHeight);
  tags::tag(toggle, tags::Kind::widget);
  const auto checked = [](lv_part_t part) { return static_cast<lv_style_selector_t>(part) | LV_STATE_CHECKED; };
  lv_obj_set_style_radius(toggle, 0, 0);
  lv_obj_set_style_border_width(toggle, kSeparatorPx, 0);
  lv_obj_set_style_border_color(toggle, kColorSecondaryLabel, 0);
  lv_obj_set_style_border_color(toggle, kColorLabel, checked(LV_PART_MAIN));
  lv_obj_set_style_radius(toggle, 0, LV_PART_KNOB);
  lv_obj_set_style_bg_color(toggle, kColorSecondaryLabel, LV_PART_KNOB);
  lv_obj_set_style_bg_color(toggle, kColorLabel, checked(LV_PART_KNOB));
  lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, LV_PART_KNOB);
  lv_obj_set_style_pad_all(toggle, -kSwitchKnobInset, LV_PART_KNOB);
  lv_obj_set_style_anim_duration(toggle, 150, 0);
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
  if (is_layer_list(list)) {  // flush in the frame: the rows inset their own words (make_row)
    set_edges(parent, Gap::paragraph, Gap::paragraph);
    lv_obj_set_style_pad_hor(parent, 0, 0);
  }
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

constexpr int32_t kChoiceBoxPx = 20;   // the checkbox's square
constexpr int32_t kChoiceTickPx = 16;  // the check in it (font_icon_small)

// The checkbox of a ChoiceMark::box row.
void make_choice_box(lv_obj_t* row, bool is_ticked, bool is_dim) {
  lv_obj_t* box = internal::make_box(row);
  lv_obj_set_size(box, kChoiceBoxPx, kChoiceBoxPx);
  lv_obj_set_style_border_width(box, kSeparatorPx, 0);
  lv_obj_set_style_border_color(box, is_ticked ? kColorAccent : is_dim ? kColorOff : kColorSeparator, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(box, tags::Kind::widget);
  if (is_ticked) internal::make_sized_icon(box, kIconCheck, &font_icon_small, kChoiceTickPx, kColorAccentText);
}

}  // namespace

lv_obj_t* add_choice_row(lv_obj_t* list, std::string_view name, std::string_view detail, std::string_view value,
                         bool is_selected, std::function<void()> on_tap, ChoiceMark mark, bool is_dim) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // make_row's title: two lines of the user's own text instead
  // Two lines with no gap fill Size::row (26 + 22 of 56): centred on the row's middle as one.
  lv_obj_t* column = stack(row, Gap::paragraph);
  lv_obj_set_width(column, 0);
  lv_obj_set_flex_grow(column, 1);
  text_cut(column, Role::item, name, is_selected ? Tone::accent : is_dim ? Tone::quiet : Tone::normal);
  if (!detail.empty()) text_cut(column, Role::body, detail, Tone::quiet);
  if (!value.empty()) {
    lv_obj_t* value_label = internal::make_line_label(row, value, Role::body, Tone::quiet);
    lv_obj_set_width(value_label, text_width(Role::body, value) + 1);
    lv_obj_set_style_max_width(value_label, LV_PCT(50), 0);
  }
  if (mark == ChoiceMark::box) {
    make_choice_box(row, is_selected, is_dim);
  } else {
    lv_obj_t* check = icon(row, kIconCheck, Role::item, Tone::accent);
    if (!is_selected) lv_obj_set_style_text_opa(check, LV_OPA_TRANSP, 0);  // keeps the values lined up
  }
  if (is_selected) {
    lv_obj_set_style_bg_color(row, kColorSelectedFill, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  }
  internal::set_on_tap(row, std::move(on_tap));
  return row;
}

lv_obj_t* add_two_line_row(lv_obj_t* list, std::string_view name, std::string_view detail, std::string_view tag,
                           bool is_dim, std::function<void()> on_tap) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // make_row's title: two lines of the user's own text instead
  // Two lines with no gap fill Size::row (26 + 22 of 56), as add_choice_row's.
  lv_obj_t* column = stack(row, Gap::paragraph);
  lv_obj_set_width(column, 0);
  lv_obj_set_flex_grow(column, 1);
  text_cut(column, Role::item, name, is_dim ? Tone::quiet : Tone::normal);
  if (!detail.empty()) text_cut(column, Role::body, detail, Tone::quiet);
  if (!tag.empty()) {
    lv_obj_t* tag_label = internal::make_line_label(row, tag, Role::label, Tone::quiet);
    lv_obj_set_width(tag_label, text_width(Role::label, tag) + 1);
  }
  internal::make_chevron(row, false, kChevronHeight, kColorSecondaryLabel);
  internal::set_on_tap(row, std::move(on_tap));
  return row;
}

namespace {

// The SIBYL slider in parent, flex-grown: on_change gets each new value, on_release the value the finger leaves it at
// (also when the press is lost: the finger slid off).
lv_obj_t* make_slider(lv_obj_t* parent, int32_t value, int32_t min, int32_t max, std::function<void(int32_t)> on_change,
                      std::function<void(int32_t)> on_release) {
  lv_obj_t* slider = lv_slider_create(parent);
  lv_obj_remove_style_all(slider);
  lv_obj_set_flex_grow(slider, 1);
  lv_obj_set_height(slider, kSliderTrackPx);
  tags::tag(slider, tags::Kind::widget);
  lv_obj_set_style_radius(slider, 0, 0);
  lv_obj_set_style_bg_color(slider, kColorFill, 0);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(slider, 0, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, kColorLabel, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(slider, 0, LV_PART_KNOB);
  lv_obj_set_style_bg_color(slider, kColorLabel, LV_PART_KNOB);
  lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
  // LVGL's knob is a square the track's height, grown by its padding: 4 wide and 20 tall here.
  lv_obj_set_style_pad_ver(slider, (kSliderKnobPx - kSliderTrackPx) / 2, LV_PART_KNOB);
  lv_obj_set_style_pad_hor(slider, (kSliderKnobWidthPx - kSliderTrackPx) / 2, LV_PART_KNOB);
  lv_obj_set_ext_click_area(slider, kMinTouchPx / 2);
  lv_slider_set_range(slider, min, max);
  lv_slider_set_value(slider, value, LV_ANIM_OFF);
  if (on_change) {
    internal::on_event(slider, LV_EVENT_VALUE_CHANGED, [slider, on_change = std::move(on_change)](lv_event_t*) {
      on_change(lv_slider_get_value(slider));
    });
  }
  if (on_release) {
    const auto released = [slider, on_release = std::move(on_release)](lv_event_t*) {
      on_release(lv_slider_get_value(slider));
    };
    internal::on_event(slider, LV_EVENT_RELEASED, released);
    internal::on_event(slider, LV_EVENT_PRESS_LOST, released);
  }
  return slider;
}

lv_obj_t* make_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                          std::function<void(int32_t)> on_change, const char* low_icon, const char* high_icon,
                          std::function<void(int32_t)> on_release) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // no title
  const bool has_icons = low_icon != nullptr && high_icon != nullptr;
  // Without icons the knob's half keeps it inside the row's margin; with them the icons keep a gap's distance.
  lv_obj_set_style_pad_hor(row, has_icons ? inset(Inset::card) : inset(Inset::card) + kSliderKnobWidthPx / 2, 0);
  lv_obj_set_style_pad_column(row, gap(Gap::icon_text) + kSliderKnobWidthPx / 2, 0);
  tags::tag(row, tags::Kind::widget);
  if (has_icons) icon(row, low_icon, Role::body, Tone::quiet);
  make_slider(row, value, min, max, std::move(on_change), std::move(on_release));
  if (has_icons) icon(row, high_icon, Role::body, Tone::quiet);
  return row;
}

// The child of parent with this layout key, or nullptr.
lv_obj_t* find_keyed(lv_obj_t* parent, const char* key) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(parent); ++index) {
    lv_obj_t* child = lv_obj_get_child(parent, static_cast<int32_t>(index));
    const tags::Tag* tag = tags::get_tag(child);
    if (tag != nullptr && tag->layout_key == key) return child;
  }
  return nullptr;
}

}  // namespace

lv_obj_t* add_slider_row(lv_obj_t* list, int32_t value, int32_t min, int32_t max,
                         std::function<void(int32_t)> on_change, const char* low_icon, const char* high_icon,
                         std::function<void(int32_t)> on_release) {
  return make_slider_row(list, value, min, max, std::move(on_change), low_icon, high_icon, std::move(on_release));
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

lv_obj_t* add_labelled_row(lv_obj_t* list, std::string_view label, std::string_view value,
                           std::function<void()> on_tap) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // make_row's title: the label over the value instead
  // The two lines (16 + 4 + 22 of 56) centred on the row's middle as one.
  lv_obj_t* column = stack(row, Gap::tight);
  lv_obj_set_width(column, 0);
  lv_obj_set_flex_grow(column, 1);
  text(column, Role::label, label);
  lv_obj_t* shown = text_cut(column, Role::body, value);
  set_layout_key(shown, kLabelledValueKey);
  // The state slot before the chevron (WakeOnPresence.dc.html's Someone there), hidden while empty.
  lv_obj_t* state = internal::make_line_label(row, {}, Role::body, Tone::normal);
  set_layout_key(state, kLabelledStateKey);
  lv_obj_add_flag(state, LV_OBJ_FLAG_HIDDEN);
  internal::make_chevron(row, false, kChevronHeight, kColorSecondaryLabel);
  internal::set_on_tap(row, std::move(on_tap));
  return row;
}

void set_labelled_row_state(lv_obj_t* row, std::string_view state, Tone tone) {
  lv_obj_t* shown = find_keyed(row, kLabelledStateKey);
  if (shown == nullptr) return;
  if (state.empty()) {
    lv_obj_add_flag(shown, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  set_text(shown, state);
  set_tone(shown, tone);
  lv_obj_set_width(shown, text_width(Role::body, state) + 1);
  lv_obj_set_style_max_width(shown, LV_PCT(50), 0);
  lv_obj_remove_flag(shown, LV_OBJ_FLAG_HIDDEN);
}

void set_labelled_row_value(lv_obj_t* row, std::string_view value) {
  lv_obj_t* column = lv_obj_get_child(row, 0);
  if (lv_obj_t* shown = column != nullptr ? find_keyed(column, kLabelledValueKey) : nullptr) set_text(shown, value);
}

void set_row_body_lines(lv_obj_t* row, std::string_view first, std::string_view second) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(row); ++index) {
    lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(index));
    if (lv_obj_get_style_flex_grow(child, LV_PART_MAIN) != 1) continue;
    lv_obj_delete(child);
    // Two body lines with no gap (22 + 22 of 56), centred on the row's middle as one.
    lv_obj_t* column = stack(row, Gap::paragraph);
    lv_obj_set_width(column, 0);
    lv_obj_set_flex_grow(column, 1);
    lv_obj_move_to_index(column, static_cast<int32_t>(index));
    lv_obj_set_width(text(column, Role::body, first), LV_PCT(100));
    lv_obj_set_width(text(column, Role::body, second, Tone::quiet), LV_PCT(100));
    return;
  }
}

lv_obj_t* add_slider_columns_row(lv_obj_t* list, std::span<const SliderColumn> columns) {
  lv_obj_t* row = make_row(list, {});
  lv_obj_delete(lv_obj_get_child(row, 0));  // no title: each column has its label
  lv_obj_set_height(row, kSliderColumnsRowPx);
  lv_obj_set_style_pad_column(row, gap(Gap::columns), 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_STATE_PRESSED);  // the sliders take the touch, not the row
  tags::tag(row, tags::Kind::widget);
  for (const SliderColumn& column : columns) {
    lv_obj_t* box = stack(row, Gap::tight);
    lv_obj_set_width(box, 0);
    lv_obj_set_flex_grow(box, 1);
    set_layout_key(box, kSliderColumnKey);
    text(box, Role::label, column.label);
    lv_obj_t* track = line(box, Gap::in_line);
    lv_obj_set_width(track, LV_PCT(100));
    // The knob's half past the track's ends stays inside the column.
    lv_obj_set_style_pad_hor(track, kSliderKnobWidthPx / 2, 0);
    make_slider(track, column.value, column.min, column.max, column.on_change, column.on_release);
    lv_obj_t* value = text(track, Role::body, column.value_text);
    lv_obj_set_width(value, kSliderValuePx);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
  }
  return row;
}

void set_slider_column(lv_obj_t* row, size_t index, int32_t value, std::string_view value_text) {
  size_t seen = 0;
  for (uint32_t child_index = 0; child_index < lv_obj_get_child_count(row); ++child_index) {
    lv_obj_t* box = lv_obj_get_child(row, static_cast<int32_t>(child_index));
    const tags::Tag* tag = tags::get_tag(box);
    if (tag == nullptr || tag->layout_key != kSliderColumnKey || seen++ != index) continue;
    lv_obj_t* track = lv_obj_get_child(box, 1);
    lv_obj_t* slider = lv_obj_get_child(track, 0);
    lv_obj_t* words = lv_obj_get_child(track, 1);
    set_text(words, value_text);
    if (!lv_obj_has_state(slider, LV_STATE_PRESSED) && lv_slider_get_value(slider) != value) {
      lv_slider_set_value(slider, value, LV_ANIM_OFF);
    }
    return;
  }
}

}  // namespace ui_kit
