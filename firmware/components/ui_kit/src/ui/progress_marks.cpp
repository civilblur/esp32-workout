// make_progress_marks (a mark per set) and make_progress_line (the rest's bar).
#include <algorithm>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

struct MarkSize {
  int32_t width;
  int32_t height;
  int32_t gap;
};
constexpr MarkSize kSmallMark{14, 3, 3};
constexpr MarkSize kLargeMark{20, 4, kSpace4};
constexpr int32_t kLinePx = 3;

lv_color_t get_mark_color(MarkTone tone) {
  switch (tone) {
    case MarkTone::done:
      return kColorLabel;
    case MarkTone::next:
      return kColorAccent;
    case MarkTone::open:
      break;
  }
  return kColorOff;
}

void draw_line(lv_event_t* e) {
  lv_obj_t* line_obj = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  const auto permille = static_cast<int32_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(line_obj)));
  lv_area_t area;
  lv_obj_get_coords(line_obj, &area);
  const int32_t filled = lv_area_get_width(&area) * permille / 1000;
  if (filled <= 0) return;
  area.x2 = area.x1 + filled - 1;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = kColorAccent;
  lv_draw_rect(lv_event_get_layer(e), &dsc, &area);
}

}  // namespace

lv_obj_t* make_progress_marks(lv_obj_t* parent, std::span<const MarkTone> tones, bool is_large) {
  const MarkSize& mark = is_large ? kLargeMark : kSmallMark;
  lv_obj_t* marks = internal::make_box(parent);
  lv_obj_set_flex_flow(marks, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(marks, mark.gap, 0);
  tags::tag(marks, tags::Kind::widget);
  lv_obj_set_user_data(marks, const_cast<MarkSize*>(&mark));  // update_progress_marks'
  update_progress_marks(marks, tones);
  return marks;
}

void update_progress_marks(lv_obj_t* marks, std::span<const MarkTone> tones) {
  const auto& mark = *static_cast<const MarkSize*>(lv_obj_get_user_data(marks));
  while (lv_obj_get_child_count(marks) > tones.size()) lv_obj_delete(lv_obj_get_child(marks, -1));
  while (lv_obj_get_child_count(marks) < tones.size()) {
    lv_obj_t* box = internal::make_box(marks);
    lv_obj_set_size(box, mark.width, mark.height);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  }
  for (size_t index = 0; index < tones.size(); ++index) {
    lv_obj_set_style_bg_color(lv_obj_get_child(marks, static_cast<int32_t>(index)), get_mark_color(tones[index]), 0);
  }
}

lv_obj_t* make_progress_line(lv_obj_t* parent) {
  lv_obj_t* line_obj = internal::make_box(parent);
  lv_obj_set_size(line_obj, LV_PCT(100), kLinePx);
  lv_obj_set_style_bg_color(line_obj, kColorOff, 0);
  lv_obj_set_style_bg_opa(line_obj, LV_OPA_COVER, 0);
  tags::tag(line_obj, tags::Kind::widget);
  lv_obj_add_event_cb(line_obj, draw_line, LV_EVENT_DRAW_MAIN_END, nullptr);
  return line_obj;
}

void set_progress_line(lv_obj_t* line_obj, int32_t permille) {
  const auto value = static_cast<intptr_t>(std::clamp<int32_t>(permille, 0, 1000));
  if (reinterpret_cast<intptr_t>(lv_obj_get_user_data(line_obj)) == value) return;
  lv_obj_set_user_data(line_obj, reinterpret_cast<void*>(value));
  lv_obj_invalidate(line_obj);
}

}  // namespace ui_kit
