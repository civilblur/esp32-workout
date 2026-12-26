// make_follow_chart and make_arrow (LightFollow.dc.html): the chart draws its lines and dot in one object, its words as
// children placed in its frame; the arrow is drawn.
#include <algorithm>
#include <memory>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kLinePx = 1;
constexpr int32_t kDotPx = 8;
constexpr int32_t kDashPx = 2;
constexpr int32_t kDashGapPx = 4;
constexpr int32_t kYWordsEndPx = 30;   // the y words end here (right aligned), left of the axis at 36
constexpr int32_t kWordGapPx = kSpace8;  // between the x words: a closer one is left out
constexpr int32_t kArrowPx = 16;
constexpr int32_t kArrowStrokePx = 2;

struct Chart {
  FollowChartSpec spec;
  lv_obj_t* ceiling_word = nullptr;
  lv_obj_t* floor_word = nullptr;
  lv_obj_t* zero_word = nullptr;
  lv_obj_t* max_word = nullptr;
};

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// The words: the y ones right-aligned at kYWordsEndPx, centred on the line's ends; the x ones centred under their x on
// the frame's bottom, kept inside the frame, the 0 left out when the max's word would run into it.
void place(const Chart& data) {
  const int32_t box = line_box(Role::label);
  const FollowChartSpec& spec = data.spec;
  set_text(data.ceiling_word, spec.ceiling_text);
  set_text(data.floor_word, spec.floor_text);
  set_text(data.zero_word, spec.zero_text);
  set_text(data.max_word, spec.max_text);
  lv_obj_set_pos(data.ceiling_word, kYWordsEndPx - text_width(Role::label, spec.ceiling_text),
                 kFollowChartCeilingYPx - box / 2);
  // A line over the frame's bottom (shows_x_labels false) takes the x words' place: the floor's word rises clear of it.
  const int32_t floor_top = spec.shows_x_labels
                                ? kFollowChartFloorYPx - box / 2
                                : std::min(kFollowChartFloorYPx - box / 2, kFollowChartHeightPx - line_box(Role::body) - box);
  lv_obj_set_pos(data.floor_word, kYWordsEndPx - text_width(Role::label, spec.floor_text), floor_top);
  const auto get_x = [](const std::string& word, int32_t centre_x) {
    const int32_t width = text_width(Role::label, word);
    return std::clamp<int32_t>(centre_x - width / 2, 0, kFollowChartWidthPx - width);
  };
  const int32_t zero_x = get_x(spec.zero_text, kFollowChartLeftPx);
  const int32_t max_x = get_x(spec.max_text, spec.max_x);
  const bool is_zero_room = zero_x + text_width(Role::label, spec.zero_text) + kWordGapPx <= max_x;
  lv_obj_set_pos(data.zero_word, zero_x, kFollowChartHeightPx - box);
  lv_obj_set_pos(data.max_word, max_x, kFollowChartHeightPx - box);
  set_shown(data.zero_word, spec.shows_x_labels && is_zero_room);
  set_shown(data.max_word, spec.shows_x_labels);
}

lv_point_precise_t at(const lv_area_t& frame, int32_t x, int32_t y) {
  return {static_cast<lv_value_precise_t>(frame.x1 + x), static_cast<lv_value_precise_t>(frame.y1 + y)};
}

void draw_line(lv_layer_t* layer, lv_draw_line_dsc_t& dsc, lv_point_precise_t from, lv_point_precise_t to) {
  dsc.p1 = from;
  dsc.p2 = to;
  lv_draw_line(layer, &dsc);
}

void draw(lv_obj_t* chart, const FollowChartSpec& spec, lv_layer_t* layer) {
  lv_area_t frame;
  lv_obj_get_coords(chart, &frame);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.width = kLinePx;

  line.color = kColorOff;  // the axes
  draw_line(layer, line, at(frame, kFollowChartLeftPx, kFollowChartCeilingYPx),
            at(frame, kFollowChartLeftPx, kFollowChartFloorYPx));
  draw_line(layer, line, at(frame, kFollowChartLeftPx, kFollowChartFloorYPx),
            at(frame, kFollowChartRightPx, kFollowChartFloorYPx));

  lv_draw_line_dsc_t dashed = line;
  dashed.color = kColorSecondaryLabel;
  dashed.dash_width = kDashPx;
  dashed.dash_gap = kDashGapPx;
  draw_line(layer, dashed, at(frame, spec.max_x, kFollowChartCeilingYPx), at(frame, spec.max_x, kFollowChartFloorYPx));

  line.color = kColorLabel;
  for (size_t i = 1; i < spec.line.size(); ++i) {
    draw_line(layer, line, at(frame, spec.line[i - 1].x, spec.line[i - 1].y), at(frame, spec.line[i].x, spec.line[i].y));
  }

  if (!spec.dot) return;
  const FollowChartPoint dot = *spec.dot;
  draw_line(layer, dashed, at(frame, dot.x, kFollowChartFloorYPx), at(frame, dot.x, dot.y));
  draw_line(layer, dashed, at(frame, kFollowChartLeftPx, dot.y), at(frame, dot.x, dot.y));
  lv_draw_rect_dsc_t circle;
  lv_draw_rect_dsc_init(&circle);
  circle.radius = LV_RADIUS_CIRCLE;
  circle.bg_color = kColorAccent;
  const lv_area_t area{frame.x1 + dot.x - kDotPx / 2, frame.y1 + dot.y - kDotPx / 2,
                       frame.x1 + dot.x + kDotPx / 2 - 1, frame.y1 + dot.y + kDotPx / 2 - 1};
  lv_draw_rect(layer, &circle, &area);
}

}  // namespace

lv_obj_t* make_follow_chart(lv_obj_t* parent, const FollowChartSpec& spec) {
  lv_obj_t* chart = internal::make_box(parent);
  lv_obj_set_size(chart, kFollowChartWidthPx, kFollowChartHeightPx);
  tags::tag(chart, tags::Kind::widget).is_whole = true;
  auto data = std::make_shared<Chart>();
  data->spec = spec;
  data->ceiling_word = text(chart, Role::label, spec.ceiling_text);
  data->floor_word = text(chart, Role::label, spec.floor_text);
  data->zero_word = text(chart, Role::label, spec.zero_text);
  data->max_word = text(chart, Role::label, spec.max_text);
  place(*data);
  lv_obj_set_user_data(chart, data.get());  // update_follow_chart's and get_follow_chart_dot's; the handler keeps it
  internal::on_event(chart, LV_EVENT_DRAW_MAIN,
                     [chart, data](lv_event_t* e) { draw(chart, data->spec, lv_event_get_layer(e)); });
  return chart;
}

void update_follow_chart(lv_obj_t* chart, const FollowChartSpec& spec) {
  auto* data = static_cast<Chart*>(lv_obj_get_user_data(chart));
  if (data == nullptr || data->spec == spec) return;
  data->spec = spec;
  place(*data);
  lv_obj_invalidate(chart);
}

std::optional<lv_area_t> get_follow_chart_dot(lv_obj_t* chart) {
  const auto* data = static_cast<const Chart*>(lv_obj_get_user_data(chart));
  if (data == nullptr || !data->spec.dot) return std::nullopt;
  lv_area_t frame;
  lv_obj_get_coords(chart, &frame);
  const FollowChartPoint dot = *data->spec.dot;
  return lv_area_t{frame.x1 + dot.x - kDotPx / 2, frame.y1 + dot.y - kDotPx / 2, frame.x1 + dot.x + kDotPx / 2 - 1,
                   frame.y1 + dot.y + kDotPx / 2 - 1};
}

lv_obj_t* make_arrow(lv_obj_t* parent, Role beside) {
  lv_obj_t* arrow = internal::make_box(parent);
  lv_obj_set_size(arrow, kArrowPx, line_box(beside));
  tags::tag(arrow, tags::Kind::icon).icon_px = kArrowPx;
  internal::on_event(arrow, LV_EVENT_DRAW_MAIN, [arrow](lv_event_t* e) {
    lv_area_t box;
    lv_obj_get_coords(arrow, &box);
    const int32_t middle = box.y1 + lv_area_get_height(&box) / 2;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = kArrowStrokePx;
    line.color = kColorSecondaryLabel;
    line.round_start = 1;
    line.round_end = 1;
    lv_layer_t* layer = lv_event_get_layer(e);
    const auto p = [&box, middle](int32_t x, int32_t dy) {
      return lv_point_precise_t{static_cast<lv_value_precise_t>(box.x1 + x), static_cast<lv_value_precise_t>(middle + dy)};
    };
    // As the mockup's path: M1 8h13 M9 3l5 5-5 5.
    draw_line(layer, line, p(1, 0), p(14, 0));
    draw_line(layer, line, p(9, -5), p(14, 0));
    draw_line(layer, line, p(14, 0), p(9, 5));
  });
  return arrow;
}

}  // namespace ui_kit
