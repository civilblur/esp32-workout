// make_split_bar (GLOSSARY "Split bar"): a bar whose main part opens a thing and whose chevron part offers the others.
#include <memory>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kDividerInsetPx = kSpace12;  // the divider from the bar's line and its foot

struct Bar {
  lv_obj_t* main = nullptr;
  bool has_main = false;  // made with on_main: only then may the main part take a tap
};

// A part of the bar: full height, accent_fill while pressed.
lv_obj_t* make_part(lv_obj_t* parent) {
  lv_obj_t* part = internal::make_box(parent);
  lv_obj_set_height(part, LV_PCT(100));
  lv_obj_set_style_bg_color(part, kColorPressed, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(part, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(part, LV_FLEX_FLOW_ROW);
  tags::tag(part, tags::Kind::widget);
  return part;
}

}  // namespace

SplitBar make_split_bar(lv_obj_t* parent, std::function<void()> on_main, std::function<void()> on_more) {
  auto bar = std::make_shared<Bar>();
  // The line over the bar is its own object: the parts' middle is the bar's middle.
  lv_obj_t* root = internal::make_box(parent);
  lv_obj_set_size(root, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
  tags::tag(root, tags::Kind::widget);
  lv_obj_set_user_data(root, bar.get());  // set_split_bar_main_enabled's; the delete handler below owns it
  internal::on_event(root, LV_EVENT_DELETE, [bar](lv_event_t*) {});
  separator(root);
  lv_obj_t* row = internal::make_box(root);
  lv_obj_set_size(row, LV_PCT(100), size(Size::row_two_line));
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(row, tags::Kind::widget);

  // The main part: the caller's column from the screen's margin to 12 px before the divider (or the margin).
  bar->main = make_part(row);
  lv_obj_set_width(bar->main, 0);
  lv_obj_set_flex_grow(bar->main, 1);
  lv_obj_set_flex_align(bar->main, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_left(bar->main, kMargin, 0);
  lv_obj_set_style_pad_right(bar->main, on_more ? kSpace12 : kMargin, 0);
  lv_obj_t* column = stack(bar->main, Gap::tight);
  lv_obj_set_width(column, 0);
  lv_obj_set_flex_grow(column, 1);
  lv_obj_set_height(column, LV_SIZE_CONTENT);
  bar->has_main = static_cast<bool>(on_main);
  internal::set_on_enabled_tap(bar->main, std::move(on_main));

  if (on_more) {
    lv_obj_t* divider = internal::make_box(row);
    lv_obj_set_size(divider, kSeparatorPx, size(Size::row_two_line) - 2 * kDividerInsetPx);
    lv_obj_set_style_bg_color(divider, kColorSeparator, 0);
    lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);
    tags::tag(divider, tags::Kind::widget);
    lv_obj_t* more = make_part(row);
    lv_obj_set_width(more, size(Size::split_chevron));
    lv_obj_set_flex_align(more, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    tags::tag(more, tags::Kind::widget).is_centred = true;
    internal::make_medium_icon(more, kIconExpandMore, kColorSecondaryLabel);
    internal::set_on_enabled_tap(more, std::move(on_more));
  }
  return {root, column};
}

void set_split_bar_main_enabled(lv_obj_t* split_bar, bool is_enabled) {
  auto& bar = *static_cast<Bar*>(lv_obj_get_user_data(split_bar));
  if (is_enabled && bar.has_main) {
    lv_obj_add_flag(bar.main, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_remove_flag(bar.main, LV_OBJ_FLAG_CLICKABLE);
  }
}

}  // namespace ui_kit
