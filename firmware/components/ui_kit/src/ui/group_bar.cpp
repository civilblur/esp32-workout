// make_group_bar, make_legend and make_picker: the STATS tab's other parts.
#include <algorithm>
#include <utility>

#include "ui_kit/icons.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kBarPx = 10;
constexpr int32_t kMarkWidthPx = 2;
constexpr int32_t kMarkHeightPx = 16;
constexpr int32_t kPointPx = 8;
constexpr int32_t kPartWidthPx = 10;
constexpr int32_t kPartHeightPx = 8;

void fill(lv_layer_t* layer, int32_t x, int32_t y, int32_t width, int32_t height, lv_color_t color) {
  if (width <= 0) return;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  const lv_area_t area{x, y, x + width - 1, y + height - 1};
  lv_draw_rect(layer, &dsc, &area);
}

void draw_bar(const GroupBarSpec& spec, lv_event_t* e) {
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t at;
  lv_obj_get_coords(static_cast<lv_obj_t*>(lv_event_get_current_target(e)), &at);
  const int32_t width = lv_area_get_width(&at);
  const int32_t top = at.y1 + (kMarkHeightPx - kBarPx) / 2;
  const int32_t main = width * spec.main_permille / 1000;
  const int32_t both = width * (spec.main_permille + spec.helping_permille) / 1000;
  fill(layer, at.x1, top, main, kBarPx, to_color(spec.main_rgb));
  fill(layer, at.x1 + main, top, both - main, kBarPx, to_color(spec.helping_rgb));
  const int32_t average = std::min(width * spec.average_permille / 1000, width - kMarkWidthPx);
  fill(layer, at.x1 + average, at.y1, kMarkWidthPx, kMarkHeightPx, kColorSecondaryLabel);
}

void make_mark(lv_obj_t* parent, LegendMark mark) {
  lv_obj_t* box = internal::make_box(parent);
  tags::tag(box, tags::Kind::widget);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  switch (mark) {
    case LegendMark::open_point:
    case LegendMark::marked_point:
      lv_obj_set_size(box, kPointPx, kPointPx);
      lv_obj_set_style_radius(box, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_border_width(box, kSpace2, 0);
      lv_obj_set_style_border_color(box, mark == LegendMark::marked_point ? kColorAccent : kColorLabel, 0);
      lv_obj_set_style_bg_color(box, mark == LegendMark::marked_point ? kColorAccent : kColorBackground, 0);
      break;
    case LegendMark::main_part:
    case LegendMark::helping_part:
      lv_obj_set_size(box, kPartWidthPx, kPartHeightPx);
      lv_obj_set_style_bg_color(
          box, mark == LegendMark::main_part ? kColorLabel : lv_color_mix(kColorLabel, kColorBackground, LV_OPA_50), 0);
      break;
  }
}

}  // namespace

lv_obj_t* make_group_bar(lv_obj_t* parent, const GroupBarSpec& spec) {
  lv_obj_t* bar = internal::make_box(parent);
  lv_obj_set_size(bar, LV_PCT(100), kMarkHeightPx);
  tags::tag(bar, tags::Kind::widget).is_whole = true;
  internal::on_event(bar, LV_EVENT_DRAW_MAIN, [spec](lv_event_t* e) { draw_bar(spec, e); });
  return bar;
}

lv_obj_t* make_legend(lv_obj_t* parent, std::span<const LegendItem> items) {
  lv_obj_t* legend = line(parent, Gap::columns);
  tags::tag(legend, tags::Kind::container).is_whole = true;  // spaced by its line box, not by its marks
  for (const LegendItem& item : items) {
    lv_obj_t* entry = line(legend, Gap::icon_text);
    make_mark(entry, item.mark);
    text(entry, Role::label, item.words);
  }
  return legend;
}

lv_obj_t* make_picker(lv_obj_t* parent, std::string_view name, std::function<void()> on_tap) {
  lv_obj_t* picker = line(parent, Gap::in_line);
  lv_obj_set_width(picker, 0);
  lv_obj_set_flex_grow(picker, 1);
  lv_obj_set_style_bg_color(picker, kColorAccentFill, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(picker, LV_OPA_COVER, LV_STATE_PRESSED);
  tags::tag(picker, tags::Kind::container).is_whole = true;
  lv_obj_update_layout(picker);  // the room the other items leave
  const int32_t room = lv_obj_get_width(picker) - internal::kMediumIconPx - gap(Gap::in_line);
  lv_obj_t* words = nullptr;
  if (text_width(Role::item, name) <= room) {
    words = text(picker, Role::item, name);
  } else {
    words = paragraph(picker, Role::item, fit_lines(Role::item, name, room, 2));
    lv_obj_set_width(words, room);
  }
  lv_obj_add_flag(words, kSlTextFlag);
  // A height of its own: LVGL centres nothing in a content-sized box that a min height stretched.
  lv_obj_update_layout(words);
  lv_obj_set_height(picker, std::max(size(Size::touch), lv_obj_get_height(words)));
  internal::make_medium_icon(picker, kIconExpandMore, kColorLabel);
  internal::set_on_tap(picker, std::move(on_tap));
  return picker;
}

}  // namespace ui_kit
