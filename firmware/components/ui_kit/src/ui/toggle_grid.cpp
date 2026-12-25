// make_toggle_grid, add_toggle, set_toggle_on: see ui_kit/widgets.h.
#include <utility>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// Every child 1/columns of the grid's width, the gaps out of it first.
void set_widths(lv_obj_t* grid) {
  const auto columns = static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(grid)));
  const int32_t width = (lv_obj_get_content_width(grid) - (columns - 1) * gap(Gap::in_group)) / columns;
  if (width <= 0) return;
  for (uint32_t index = 0; index < lv_obj_get_child_count(grid); ++index) {
    lv_obj_t* child = lv_obj_get_child(grid, static_cast<int32_t>(index));
    if (lv_obj_get_width(child) != width) lv_obj_set_width(child, width);
  }
}

void apply_look(lv_obj_t* toggle) {
  const bool is_on = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  lv_obj_set_style_border_color(toggle, is_on ? kColorAccent : kColorSeparator, 0);
  lv_obj_set_style_bg_opa(toggle, is_on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  set_tone(lv_obj_get_child(toggle, 0), is_on ? Tone::accent : Tone::quiet);
}

}  // namespace

lv_obj_t* make_toggle_grid(lv_obj_t* parent, int32_t columns) {
  lv_obj_t* grid = wrap(parent, Gap::in_group);
  lv_obj_set_width(grid, LV_PCT(100));
  lv_obj_set_height(grid, LV_SIZE_CONTENT);
  lv_obj_set_user_data(grid, reinterpret_cast<void*>(static_cast<intptr_t>(columns)));
  internal::on_event(grid, LV_EVENT_SIZE_CHANGED, [grid](lv_event_t*) { set_widths(grid); });
  return grid;
}

lv_obj_t* add_toggle(lv_obj_t* grid, std::string_view words, bool is_on, std::function<void(bool)> on_change) {
  lv_obj_t* toggle = internal::make_box(grid);
  lv_obj_set_height(toggle, size(Size::control));
  lv_obj_set_ext_click_area(toggle, (size(Size::touch) - size(Size::control)) / 2);
  lv_obj_set_style_border_width(toggle, kSeparatorPx, 0);
  lv_obj_set_style_bg_color(toggle, kColorAccentFill, 0);
  lv_obj_set_style_bg_color(toggle, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(toggle, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(toggle, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  tags::tag(toggle, tags::Kind::widget).is_centred = true;
  text(toggle, Role::body, words);
  lv_obj_set_state(toggle, LV_STATE_CHECKED, is_on);
  apply_look(toggle);
  internal::set_on_tap(toggle, [toggle, on_change = std::move(on_change)] {
    const bool now_on = !lv_obj_has_state(toggle, LV_STATE_CHECKED);
    set_toggle_on(toggle, now_on);
    if (on_change) on_change(now_on);
  });
  lv_obj_update_layout(grid);
  set_widths(grid);
  return toggle;
}

void set_toggle_on(lv_obj_t* toggle, bool is_on) {
  lv_obj_set_state(toggle, LV_STATE_CHECKED, is_on);
  apply_look(toggle);
}

}  // namespace ui_kit
