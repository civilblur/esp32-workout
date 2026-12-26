// make_code_boxes, make_number_pad, get_number_pad_key_centre: typing a code of digits (Pairing.dc.html). Nothing
// here logs a digit: the code is a secret.
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ui_kit/fonts.h"
#include "ui_kit/icons.h"
#include "ui_kit/model/code_box.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kCaretHeightPx = kSpace24;
constexpr int32_t kPadColumns = 3;
constexpr char kPadMark = 0;  // a pad's user data points here: get_number_pad_key_centre knows it by that

lv_color_t get_outline(CodeBoxState state) {
  switch (state) {
    case CodeBoxState::wrong: return kColorWarn;
    case CodeBoxState::caret: return kColorAccent;
    case CodeBoxState::filled: return kColorSecondaryLabel;
    case CodeBoxState::empty: break;
  }
  return kColorSeparator;
}

void set_hidden(lv_obj_t* obj, bool is_hidden) {
  if (is_hidden) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// A box's children: 0 its digit, 1 the caret line (hidden but on the caret box).
void make_code_box(lv_obj_t* row) {
  lv_obj_t* box = internal::make_box(row);
  lv_obj_set_flex_grow(box, 1);
  lv_obj_set_height(box, size(Size::code_box));
  lv_obj_set_style_border_width(box, kSeparatorPx, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(box, tags::Kind::widget).is_centred = true;
  text(box, Role::title, "");
  lv_obj_t* caret = internal::make_box(box);
  lv_obj_set_size(caret, kSeparatorPx, kCaretHeightPx);
  lv_obj_set_style_bg_color(caret, kColorAccent, 0);
  lv_obj_set_style_bg_opa(caret, LV_OPA_COVER, 0);
}

// The cell left of the 0: empty, or holding add_number_pad_action's button.
lv_obj_t* get_spare_cell(lv_obj_t* pad) { return lv_obj_get_child(lv_obj_get_child(pad, -1), 0); }

// A key: an outlined box that shows one child (a digit or an icon).
lv_obj_t* make_key(lv_obj_t* row, std::function<void()> on_tap) {
  lv_obj_t* key = internal::make_box(row);
  lv_obj_set_flex_grow(key, 1);
  lv_obj_set_height(key, size(Size::touch));
  lv_obj_set_style_border_width(key, kSeparatorPx, 0);
  lv_obj_set_style_border_color(key, kColorSeparator, 0);
  lv_obj_set_style_bg_color(key, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(key, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(key, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(key, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(key, tags::Kind::widget).is_centred = true;
  internal::set_on_enabled_tap(key, std::move(on_tap));
  return key;
}

}  // namespace

lv_obj_t* make_code_boxes(lv_obj_t* parent, const CodeBoxesSpec& spec) {
  // The code reads as two halves, twice Gap::in_line apart. Two rows, not a margin on one box: LVGL's flex grow does
  // not take a grown item's margin from the width, so the last box stuck out.
  LV_ASSERT(spec.length % 2 == 0);  // equally wide halves: an odd length would give boxes of two widths
  lv_obj_t* boxes = line(parent, Gap::columns);
  lv_obj_set_width(boxes, LV_PCT(100));
  for (int32_t half_index = 0; half_index < 2; ++half_index) {
    lv_obj_t* half = line(boxes, Gap::in_line);
    lv_obj_set_flex_grow(half, 1);
    for (int32_t index = 0; index < spec.length / 2; ++index) make_code_box(half);
  }
  update_code_boxes(boxes, spec);
  return boxes;
}

void update_code_boxes(lv_obj_t* boxes, const CodeBoxesSpec& spec) {
  int32_t index = 0;
  for (uint32_t half_index = 0; half_index < lv_obj_get_child_count(boxes); ++half_index) {
    lv_obj_t* half = lv_obj_get_child(boxes, static_cast<int32_t>(half_index));
    for (uint32_t column = 0; column < lv_obj_get_child_count(half); ++column, ++index) {
      lv_obj_t* box = lv_obj_get_child(half, static_cast<int32_t>(column));
      const CodeBoxState state = get_code_box_state(spec.digits.size(), index, spec.is_wrong, spec.has_caret);
      lv_obj_set_style_border_color(box, get_outline(state), 0);
      const size_t position = static_cast<size_t>(index);
      const bool has_digit = position < spec.digits.size();
      lv_obj_t* digit = lv_obj_get_child(box, 0);
      set_text(digit, has_digit ? std::string_view(spec.digits).substr(position, 1) : std::string_view());
      // An empty label still takes its line: hidden, so the caret is centred in the box.
      set_hidden(digit, !has_digit);
      set_hidden(lv_obj_get_child(box, 1), state != CodeBoxState::caret);
    }
  }
}

lv_obj_t* make_number_pad(lv_obj_t* parent, std::function<void(char digit)> on_digit, std::function<void()> on_delete) {
  lv_obj_t* pad = stack(parent, Gap::in_line);
  lv_obj_set_user_data(pad, const_cast<char*>(&kPadMark));
  lv_obj_t* row = nullptr;
  const auto add_row = [&] {
    row = line(pad, Gap::in_line);
    lv_obj_set_width(row, LV_PCT(100));
  };
  const auto add_digit = [&](char digit) {
    std::function<void()> on_tap;
    if (on_digit) on_tap = [on_digit, digit] { on_digit(digit); };
    lv_obj_t* key = make_key(row, std::move(on_tap));
    text(key, Role::title, std::string_view(&digit, 1));
  };
  for (int32_t index = 0; index < 9; ++index) {
    if (index % kPadColumns == 0) add_row();
    add_digit(static_cast<char>('1' + index));
  }
  add_row();
  lv_obj_t* empty = internal::make_box(row);  // left of the 0
  lv_obj_set_flex_grow(empty, 1);
  lv_obj_set_height(empty, size(Size::touch));
  add_digit('0');
  lv_obj_t* erase = icon(make_key(row, std::move(on_delete)), kIconBackspace, Role::title);
  // The glyph's line is shorter than its box: centre it, so it shares its centre with the digits.
  lv_obj_set_style_pad_top(erase, (size(Size::icon) - font_icon.line_height) / 2, 0);
  return pad;
}

std::optional<lv_point_t> get_number_pad_key_centre(lv_obj_t* obj, std::string_view key) {
  if (obj == nullptr || lv_obj_get_user_data(obj) != &kPadMark || key.size() != 1 || key[0] < '0' || key[0] > '9') {
    return std::nullopt;
  }
  for (uint32_t row_index = 0; row_index < lv_obj_get_child_count(obj); ++row_index) {
    lv_obj_t* row = lv_obj_get_child(obj, static_cast<int32_t>(row_index));
    for (uint32_t column = 0; column < lv_obj_get_child_count(row); ++column) {
      lv_obj_t* cell = lv_obj_get_child(row, static_cast<int32_t>(column));
      lv_obj_t* digit = lv_obj_get_child(cell, 0);  // the empty cell has none; delete's is an icon, never a digit
      if (digit == nullptr || !lv_obj_check_type(digit, &lv_label_class) ||
          std::string_view(lv_label_get_text(digit)) != key) {
        continue;
      }
      lv_area_t area;
      lv_obj_get_coords(cell, &area);
      return lv_point_t{(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    }
  }
  return std::nullopt;
}

void set_number_pad_enabled(lv_obj_t* pad, bool is_enabled) {
  lv_obj_t* spare = get_spare_cell(pad);
  for (uint32_t row_index = 0; row_index < lv_obj_get_child_count(pad); ++row_index) {
    lv_obj_t* row = lv_obj_get_child(pad, static_cast<int32_t>(row_index));
    for (uint32_t column = 0; column < lv_obj_get_child_count(row); ++column) {
      lv_obj_t* key = lv_obj_get_child(row, static_cast<int32_t>(column));
      if (key == spare) continue;  // the empty cell, or the action in it
      lv_obj_set_style_border_color(key, is_enabled ? kColorSeparator : kColorOff, 0);
      lv_obj_set_style_text_color(lv_obj_get_child(key, 0), is_enabled ? kColorLabel : kColorSecondaryLabel, 0);
      if (is_enabled) {
        lv_obj_add_flag(key, LV_OBJ_FLAG_CLICKABLE);
      } else {
        lv_obj_remove_flag(key, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_state(key, LV_STATE_PRESSED);  // disabled under the finger
      }
    }
  }
}

lv_obj_t* add_number_pad_action(lv_obj_t* pad, std::string_view words, std::function<void()> on_tap) {
  lv_obj_t* cell = get_spare_cell(pad);
  lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
  lv_obj_t* button = make_button(cell, BilingualText{std::string(words), {}}, ButtonStyle::filled, std::move(on_tap));
  lv_obj_set_width(button, LV_PCT(100));
  return button;
}

lv_obj_t* make_code_field(lv_obj_t* parent) {
  lv_obj_t* field = internal::make_box(parent);
  lv_obj_set_width(field, LV_PCT(100));
  lv_obj_set_height(field, size(Size::code_box));
  lv_obj_set_style_border_width(field, kSeparatorPx, 0);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(field, tags::Kind::widget).is_centred = true;
  text(field, Role::title, "");
  update_code_field(field, {}, false);
  return field;
}

void update_code_field(lv_obj_t* field, std::string_view digits, bool is_wrong) {
  lv_obj_set_style_border_color(field, is_wrong ? kColorWarn : kColorAccent, 0);
  lv_obj_t* shown = lv_obj_get_child(field, 0);
  set_text(shown, digits);
  set_hidden(shown, digits.empty());
}

}  // namespace ui_kit
