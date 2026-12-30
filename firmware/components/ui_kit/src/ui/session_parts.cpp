// The session screen's parts: the glyph and label buttons and the two panes with their list rows.
#include <algorithm>
#include <utility>

#include "ui_kit/fonts.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kSmallIconPx = 16;  // font_icon_small's box
constexpr int32_t kRowMarkPx = 2;
constexpr int32_t kRowPadLeft = kSpace8 + kSpace2;  // inside the mark
constexpr int32_t kRowPadRight = kSpace12;

void add_press_fill(lv_obj_t* obj) {
  lv_obj_set_style_bg_color(obj, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
}

}  // namespace

lv_obj_t* make_compact_button(lv_obj_t* parent, std::string_view words, std::function<void()> on_tap) {
  lv_obj_t* button = make_button(parent, {std::string(words), {}}, ButtonStyle::plain, std::move(on_tap));
  const int32_t sides = 2 * (gap(Gap::columns) + lv_obj_get_style_border_width(button, LV_PART_MAIN));
  lv_obj_set_size(button, text_width(Role::button, words) + sides, size(Size::control));
  lv_obj_set_ext_click_area(button, (size(Size::touch) - size(Size::control)) / 2);
  return button;
}

lv_obj_t* make_glyph_button(lv_obj_t* parent, const char* glyph, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_size(button, size(Size::control), size(Size::control));
  lv_obj_set_ext_click_area(button, (size(Size::touch) - size(Size::control)) / 2);
  add_press_fill(button);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(button, tags::Kind::widget).is_centred = true;
  internal::make_medium_icon(button, glyph, kColorSecondaryLabel);
  internal::set_on_tap(button, std::move(on_tap));
  return button;
}

lv_obj_t* make_label_button(lv_obj_t* parent, std::string_view words, const char* glyph, std::function<void()> on_tap) {
  lv_obj_t* button = internal::make_box(parent);
  lv_obj_set_height(button, size(Size::touch));
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(button, kSpace8, 0);
  tags::tag(button, tags::Kind::widget);
  text(button, Role::label, words);
  if (on_tap && glyph != nullptr) {
    internal::make_sized_icon(button, glyph, &font_icon_small, kSmallIconPx, kColorSecondaryLabel);
  }
  if (on_tap) add_press_fill(button);
  internal::set_on_tap(button, std::move(on_tap));
  return button;
}

void fit_label_button(lv_obj_t* button, int32_t width_px) {
  lv_obj_t* words = lv_obj_get_child(button, 0);
  if (words == nullptr) return;
  lv_obj_t* glyph = lv_obj_get_child(button, 1);
  const int32_t pad_column = lv_obj_get_style_pad_column(button, 0);
  const int32_t room = width_px - lv_obj_get_style_pad_left(button, 0) - lv_obj_get_style_pad_right(button, 0);
  const std::string whole = lv_label_get_text(words);
  const int32_t glyph_px = glyph != nullptr ? kSmallIconPx + pad_column : 0;
  if (text_width(Role::label, whole) + glyph_px <= room) return;
  const size_t space = whole.rfind(' ');
  if (space == std::string::npos) return;  // one word: as it is
  // The words up to the last space over the rest, the glyph after the rest: WEIGHT / (KG) and the dumbbell.
  lv_label_set_text(words, whole.substr(0, space).c_str());
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_t* last = internal::make_box(button);
  lv_obj_set_size(last, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(last, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(last, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(last, pad_column, 0);
  lv_obj_remove_flag(last, LV_OBJ_FLAG_CLICKABLE);  // the button's tap
  tags::tag(last, tags::Kind::widget);
  text(last, Role::label, whole.substr(space + 1));
  if (glyph != nullptr) lv_obj_set_parent(glyph, last);
}

SidePanes make_side_panes(lv_obj_t* parent) {
  static const int32_t columns[] = {size(Size::session_list), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
  SidePanes panes{};
  panes.root = internal::make_box(parent);
  lv_obj_set_size(panes.root, LV_PCT(100), LV_PCT(100));
  // A grid, not a flex row: two panes, not a line of items to set on one baseline.
  lv_obj_set_layout(panes.root, LV_LAYOUT_GRID);
  lv_obj_set_grid_dsc_array(panes.root, columns, rows);
  tags::tag(panes.root, tags::Kind::widget);

  panes.list = internal::make_box(panes.root);
  lv_obj_set_grid_cell(panes.list, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  lv_obj_set_style_border_side(panes.list, LV_BORDER_SIDE_RIGHT, 0);
  lv_obj_set_style_border_width(panes.list, kSeparatorPx, 0);
  lv_obj_set_style_border_color(panes.list, kColorSeparator, 0);
  lv_obj_set_flex_flow(panes.list, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_flag(panes.list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(panes.list, LV_DIR_VER);
  tags::tag(panes.list, tags::Kind::widget);

  panes.main = stack(panes.root, Gap::paragraph);
  lv_obj_set_grid_cell(panes.main, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
  return panes;
}

lv_obj_t* add_side_row(lv_obj_t* list, int32_t height_px, std::function<void()> on_tap) {
  lv_obj_t* row = internal::make_box(list);
  lv_obj_set_size(row, LV_PCT(100), height_px);
  lv_obj_set_style_pad_left(row, kRowPadLeft, 0);
  lv_obj_set_style_pad_right(row, kRowPadRight, 0);
  lv_obj_set_style_pad_column(row, kSpace8, 0);
  lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
  lv_obj_set_style_border_width(row, kRowMarkPx, 0);
  lv_obj_set_style_border_color(row, kColorAccent, 0);
  lv_obj_set_style_bg_color(row, kColorAccentFill, 0);
  add_press_fill(row);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(row, tags::Kind::widget);
  set_side_row_selected(row, false);
  internal::set_on_tap(row, std::move(on_tap));
  return row;
}

void set_side_row_selected(lv_obj_t* row, bool is_selected) {
  lv_obj_set_style_border_opa(row, is_selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(row, is_selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

}  // namespace ui_kit
