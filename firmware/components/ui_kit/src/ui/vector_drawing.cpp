// make_vector_drawing: an object that paints a VectorDrawing in its draw event, filled rows and line segments.
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "ui_kit/triangle_rows.h"
#include "ui_kit/widgets.h"
#include "widget_internal.h"

namespace ui_kit {
namespace {

// The mockup's shares of the text colour (ghost) and the accent (grid) on the background, dark and light.
float get_ghost_share() { return get_appearance() == Appearance::dark ? 0.55f : 0.50f; }
float get_grid_share() { return get_appearance() == Appearance::dark ? 0.10f : 0.12f; }

lv_color_t mix_colors(lv_color_t over, lv_color_t under, float share) {
  return lv_color_mix(over, under, static_cast<uint8_t>(std::lround(share * 255)));
}

lv_color_t get_ink_color(Ink ink, uint32_t rgb) {
  switch (ink) {
    case Ink::background:
      return kColorBackground;
    case Ink::text:
      return kColorLabel;
    case Ink::ghost:
      return mix_colors(kColorLabel, kColorBackground, get_ghost_share());
    case Ink::line:
      return kColorSeparator;
    case Ink::accent:
      return kColorAccent;
    case Ink::accent_fill:
      return kColorAccentFill;
    case Ink::grid:
      return mix_colors(kColorAccent, kColorBackground, get_grid_share());
    case Ink::rgb:
    case Ink::none:
      break;
  }
  return to_color(rgb);
}

// The inks as they were when the object was made (a screen keeps the appearance it was built with).
struct Paint {
  VectorDrawing drawing;
  int32_t size_px;
  std::array<lv_color_t, static_cast<size_t>(Ink::rgb)> inks;

  lv_color_t get(Ink ink, uint32_t rgb) const {
    return ink == Ink::rgb ? to_color(rgb) : inks[static_cast<size_t>(ink)];
  }
};

// The stroke of one shape: solid segments, or the dashes cut out of them (LVGL dashes only level and upright lines).
class Stroke {
 public:
  Stroke(lv_layer_t* layer, const Paint& paint, const VectorShape& shape, float scale)
      : layer_(layer), on_(shape.dash_on10 / 10.0f * scale), off_(shape.dash_off10 / 10.0f * scale) {
    lv_draw_line_dsc_init(&line_);
    line_.color = paint.get(shape.stroke, shape.stroke_rgb);
    line_.width = std::max<int32_t>(1, std::lround(shape.width10 / 10.0f * scale));
    is_round_ = shape.is_round_cap;
    left_ = on_;
  }

  // One segment of the outline, in pixels; the dash pattern runs on from the segment before. joins: this segment's
  // ends meet another one, so a thick line is rounded there to close the notch.
  void add(PixelPoint from, PixelPoint to, bool joins_from, bool joins_to) {
    const bool is_thick = line_.width > 2;
    if (on_ <= 0) {
      draw(from, to, is_round_ || (joins_from && is_thick), is_round_ || (joins_to && is_thick));
      return;
    }
    const float length = std::hypot(to.x - from.x, to.y - from.y);
    if (length <= 0) return;
    const PixelPoint unit{(to.x - from.x) / length, (to.y - from.y) / length};
    float at = 0;
    while (at < length) {
      const float step = std::min(left_, length - at);
      if (is_on_) {
        draw({from.x + unit.x * at, from.y + unit.y * at}, {from.x + unit.x * (at + step), from.y + unit.y * (at + step)},
             is_round_, is_round_);
      }
      at += step;
      left_ -= step;
      if (left_ <= 0) {
        is_on_ = !is_on_;
        left_ = is_on_ ? on_ : off_;
      }
    }
  }

 private:
  void draw(PixelPoint from, PixelPoint to, bool round_from, bool round_to) {
    const lv_area_t& clip = layer_->_clip_area;
    const auto reach = static_cast<float>(line_.width);
    if (std::max(from.x, to.x) + reach < clip.x1 || std::min(from.x, to.x) - reach > clip.x2 ||
        std::max(from.y, to.y) + reach < clip.y1 || std::min(from.y, to.y) - reach > clip.y2) {
      return;
    }
    line_.p1 = {static_cast<lv_value_precise_t>(std::lround(from.x)), static_cast<lv_value_precise_t>(std::lround(from.y))};
    line_.p2 = {static_cast<lv_value_precise_t>(std::lround(to.x)), static_cast<lv_value_precise_t>(std::lround(to.y))};
    line_.round_start = round_from;
    line_.round_end = round_to;
    lv_draw_line(layer_, &line_);
  }

  lv_layer_t* layer_;
  lv_draw_line_dsc_t line_;
  float on_;
  float off_;
  float left_ = 0;
  bool is_on_ = true;
  bool is_round_ = false;
};

// Fills the triangles' union, one pixel row at a time: lv_draw_triangle anti-aliases both sides of a shared edge,
// which leaves a seam through the shape. The outline drawn over it smooths the rim.
template <class ToPx>
void fill_triangles(lv_layer_t* layer, lv_color_t color, std::span<const VectorPoint> points,
                    std::span<const std::array<uint16_t, 3>> triangles, const ToPx& to_px) {
  lv_draw_rect_dsc_t fill;
  lv_draw_rect_dsc_init(&fill);
  fill.bg_color = color;
  fill.bg_opa = LV_OPA_COVER;

  std::vector<PixelTriangle> corners;
  corners.reserve(triangles.size());
  float top = std::numeric_limits<float>::max();
  float bottom = std::numeric_limits<float>::lowest();
  for (const auto& triangle : triangles) {
    corners.push_back({to_px(points[triangle[0]]), to_px(points[triangle[1]]), to_px(points[triangle[2]])});
    for (const PixelPoint corner : corners.back()) {
      top = std::min(top, corner.y);
      bottom = std::max(bottom, corner.y);
    }
  }
  if (corners.empty()) return;
  // Only the rows being drawn now.
  const int32_t first_row = std::max(static_cast<int32_t>(std::floor(top)), layer->_clip_area.y1);
  const int32_t end_row = std::min(static_cast<int32_t>(std::ceil(bottom)), layer->_clip_area.y2 + 1);
  std::vector<RowSpan> spans;  // one per triangle that crosses the row
  for (int32_t y = first_row; y < end_row; ++y) {
    spans.clear();
    for (const PixelTriangle& triangle : corners) {
      if (const auto span = get_row_span(triangle, y + 0.5f)) spans.push_back(*span);
    }
    std::ranges::sort(spans, {}, &RowSpan::first);
    for (size_t i = 0; i < spans.size();) {
      auto [first, last] = spans[i];
      for (++i; i < spans.size() && spans[i].first <= last + 1; ++i) last = std::max(last, spans[i].last);
      const lv_area_t row{first, y, last, y};
      lv_draw_rect(layer, &fill, &row);
    }
  }
}

void draw_drawing(lv_obj_t* object, lv_layer_t* layer, const Paint& paint) {
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  const VectorDrawing& drawing = paint.drawing;
  const float scale = static_cast<float>(paint.size_px) / drawing.view_units;
  const auto to_px = [&](VectorPoint point) {
    return PixelPoint{area.x1 + point.x10 / 10.0f * scale, area.y1 + point.y10 / 10.0f * scale};
  };
  for (const VectorShape& shape : drawing.shapes) {
    const auto points = drawing.points.subspan(shape.first_point, shape.point_count);
    if (shape.fill != Ink::none) {
      fill_triangles(layer, paint.get(shape.fill, shape.fill_rgb), points,
                     drawing.triangles.subspan(shape.first_triangle, shape.triangle_count), to_px);
    }
    if (shape.stroke == Ink::none) continue;
    Stroke stroke(layer, paint, shape, scale);
    const size_t count = points.size();
    const size_t segments = shape.is_closed ? count : count - 1;
    for (size_t i = 0; i < segments; ++i) {
      stroke.add(to_px(points[i]), to_px(points[(i + 1) % count]), shape.is_closed || i > 0,
                 shape.is_closed || i + 1 < segments);
    }
  }
}

}  // namespace

lv_obj_t* make_vector_drawing(lv_obj_t* parent, const VectorDrawing& drawing, int32_t size_px) {
  lv_obj_t* object = internal::make_box(parent);
  const int32_t view_width = drawing.view_width != 0 ? drawing.view_width : drawing.view_units;
  lv_obj_set_size(object, (view_width * size_px + drawing.view_units / 2) / drawing.view_units, size_px);
  Paint paint{drawing, size_px, {}};
  for (size_t i = 0; i < paint.inks.size(); ++i) paint.inks[i] = get_ink_color(static_cast<Ink>(i), 0);
  internal::on_event(object, LV_EVENT_DRAW_MAIN, [object, paint](lv_event_t* event) {
    draw_drawing(object, lv_event_get_layer(event), paint);
  });
  return object;
}

uint32_t measure_redraw_ms(lv_obj_t* obj) {
  lv_refr_now(nullptr);  // whatever else is waiting is not counted
  lv_obj_invalidate(obj);
  const uint32_t start = lv_tick_get();
  lv_refr_now(nullptr);
  return lv_tick_elaps(start);
}

}  // namespace ui_kit
