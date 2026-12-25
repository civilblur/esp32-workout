// make_point_chart: one object that draws the grid, the line and the circles, its words as children.
#include <algorithm>
#include <memory>

#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

constexpr int32_t kAxisPx = 26;       // the y words' column, right aligned
constexpr int32_t kPlotLeftPx = 32;   // where the grid begins
constexpr int32_t kTopPx = 24;        // the highest grid line: room for a point's label
constexpr int32_t kBottomPx = 26;     // under the lowest one: the x words
constexpr int32_t kInsetPx = 12;      // the first and last day, from the plot's ends
constexpr int32_t kPointPx = 8;
constexpr int32_t kOutlinePx = 2;
constexpr int32_t kLinePx = 2;
constexpr int32_t kLabelAbovePx = 22;  // a label's top over its point's centre
constexpr int32_t kLeadPx = 4;         // an x word starts this far before its day
constexpr int32_t kWordGapPx = kSpace8;

struct Chart {
  PointChartSpec spec;
  std::vector<lv_obj_t*> y_words, x_words, point_words;  // point_words: empty without labels
};

lv_point_t get_point(const PointChartSpec& spec, const lv_area_t& at, int32_t day, int32_t value) {
  const int32_t width = lv_area_get_width(&at) - kPlotLeftPx - 2 * kInsetPx;
  const int32_t height = lv_area_get_height(&at) - kTopPx - kBottomPx;
  const int32_t days = spec.last_day - spec.first_day;
  const int32_t span = spec.y_max - spec.y_min;
  const int32_t x = days > 0 ? static_cast<int32_t>(int64_t{day - spec.first_day} * width / days) : width / 2;
  const int32_t rise = span > 0 ? static_cast<int32_t>(int64_t{value - spec.y_min} * height / span) : height / 2;
  return {at.x1 + kPlotLeftPx + kInsetPx + x, at.y1 + kTopPx + height - rise};
}

void set_shown(lv_obj_t* obj, bool is_shown) {
  if (is_shown) {
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

// Where the words go, from the chart's size.
void place(lv_obj_t* chart, const Chart& data) {
  const int32_t width = lv_obj_get_width(chart);
  const int32_t height = lv_obj_get_height(chart);
  const lv_area_t at{0, 0, width - 1, height - 1};
  const int32_t box = line_box(Role::label);
  const PointChartSpec& spec = data.spec;

  for (size_t i = 0; i < data.y_words.size(); ++i) {
    const int32_t y = get_point(spec, at, spec.first_day, spec.y_labels[i].value).y;
    lv_obj_set_pos(data.y_words[i], kAxisPx - text_width(Role::label, spec.y_labels[i].text), y - box / 2);
  }

  // Every word, else every second, third …: the shown ones stay evenly spread.
  const size_t count = data.x_words.size();
  const auto get_x = [&](size_t i) {
    const int32_t word = text_width(Role::label, spec.x_labels[i].text);
    const int32_t day_x = get_point(spec, at, spec.x_labels[i].value, spec.y_min).x;
    return std::clamp(day_x - kLeadPx, kPlotLeftPx, std::max(kPlotLeftPx, width - word));
  };
  const auto fits = [&](size_t stride) {
    for (size_t i = stride; i < count; i += stride) {
      const size_t before = i - stride;
      if (get_x(i) < get_x(before) + text_width(Role::label, spec.x_labels[before].text) + kWordGapPx) return false;
    }
    return true;
  };
  size_t stride = 1;
  while (stride < count && !fits(stride)) ++stride;
  for (size_t i = 0; i < count; ++i) {
    set_shown(data.x_words[i], i % stride == 0);
    lv_obj_set_pos(data.x_words[i], get_x(i), height - box);
  }

  std::vector<lv_area_t> placed;
  for (const bool is_marked : {true, false}) {
    for (size_t i = 0; i < data.point_words.size(); ++i) {
      const ChartPoint& point = spec.points[i];
      if (point.is_marked != is_marked) continue;
      const lv_point_t centre = get_point(spec, at, point.x_day, point.y);
      const int32_t word = text_width(Role::label, point.label);
      const lv_area_t area{centre.x - word / 2, centre.y - kLabelAbovePx, centre.x - word / 2 + word - 1,
                           centre.y - kLabelAbovePx + box - 1};
      const bool is_taken = std::ranges::any_of(placed, [&area](const lv_area_t& other) {
        return area.x1 <= other.x2 + kSpace4 && other.x1 <= area.x2 + kSpace4 && area.y1 <= other.y2 &&
               other.y1 <= area.y2;
      });
      set_shown(data.point_words[i], !is_taken);
      if (is_taken) continue;
      lv_obj_set_pos(data.point_words[i], area.x1, area.y1);
      placed.push_back(area);
    }
  }
}

void draw(lv_obj_t* chart, const PointChartSpec& spec, lv_layer_t* layer) {
  lv_area_t at;
  lv_obj_get_coords(chart, &at);

  lv_draw_rect_dsc_t grid;
  lv_draw_rect_dsc_init(&grid);
  grid.bg_color = lv_color_mix(kColorOff, kColorBackground, LV_OPA_50);  // the mockup's half strength, opaque
  for (const ChartAxisLabel& label : spec.y_labels) {
    const int32_t y = get_point(spec, at, spec.first_day, label.value).y;
    const lv_area_t line{at.x1 + kPlotLeftPx, y, at.x2, y};
    lv_draw_rect(layer, &grid, &line);
  }

  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = kColorSecondaryLabel;
  line.width = kLinePx;
  line.round_start = 1;
  line.round_end = 1;
  for (size_t i = 1; i < spec.points.size(); ++i) {
    const lv_point_t from = get_point(spec, at, spec.points[i - 1].x_day, spec.points[i - 1].y);
    const lv_point_t to = get_point(spec, at, spec.points[i].x_day, spec.points[i].y);
    line.p1 = {static_cast<lv_value_precise_t>(from.x), static_cast<lv_value_precise_t>(from.y)};
    line.p2 = {static_cast<lv_value_precise_t>(to.x), static_cast<lv_value_precise_t>(to.y)};
    lv_draw_line(layer, &line);
  }

  lv_draw_rect_dsc_t circle;
  lv_draw_rect_dsc_init(&circle);
  circle.radius = LV_RADIUS_CIRCLE;
  circle.border_width = kOutlinePx;
  for (const ChartPoint& point : spec.points) {
    const lv_point_t centre = get_point(spec, at, point.x_day, point.y);
    const lv_area_t area{centre.x - kPointPx / 2, centre.y - kPointPx / 2, centre.x + kPointPx / 2 - 1,
                         centre.y + kPointPx / 2 - 1};
    circle.bg_color = point.is_marked ? kColorAccent : kColorBackground;
    circle.border_color = point.is_marked ? kColorAccent : kColorLabel;
    lv_draw_rect(layer, &circle, &area);
  }
}

}  // namespace

lv_obj_t* make_point_chart(lv_obj_t* parent, const PointChartSpec& spec) {
  lv_obj_t* chart = internal::make_box(parent);
  lv_obj_set_width(chart, LV_PCT(100));
  tags::tag(chart, tags::Kind::widget).is_whole = true;
  auto data = std::make_shared<Chart>();
  data->spec = spec;
  for (const ChartAxisLabel& label : spec.y_labels) data->y_words.push_back(text(chart, Role::label, label.text));
  for (const ChartAxisLabel& label : spec.x_labels) data->x_words.push_back(text(chart, Role::label, label.text));
  if (spec.shows_point_labels) {
    for (const ChartPoint& point : spec.points) {
      data->point_words.push_back(
          text(chart, Role::label, point.label, point.is_marked ? Tone::accent : Tone::normal));
    }
  }
  lv_obj_set_user_data(chart, data.get());  // get_point_chart_points'; the handlers keep it
  internal::on_event(chart, LV_EVENT_SIZE_CHANGED, [chart, data](lv_event_t*) { place(chart, *data); });
  internal::on_event(chart, LV_EVENT_DRAW_MAIN,
                     [chart, data](lv_event_t* e) { draw(chart, data->spec, lv_event_get_layer(e)); });
  return chart;
}

std::vector<lv_area_t> get_point_chart_points(lv_obj_t* chart) {
  const PointChartSpec& spec = static_cast<const Chart*>(lv_obj_get_user_data(chart))->spec;
  lv_area_t at;
  lv_obj_get_coords(chart, &at);
  std::vector<lv_area_t> areas;
  for (const ChartPoint& point : spec.points) {
    const lv_point_t centre = get_point(spec, at, point.x_day, point.y);
    areas.push_back({centre.x - kPointPx / 2, centre.y - kPointPx / 2, centre.x + kPointPx / 2 - 1,
                     centre.y + kPointPx / 2 - 1});
  }
  return areas;
}

}  // namespace ui_kit
