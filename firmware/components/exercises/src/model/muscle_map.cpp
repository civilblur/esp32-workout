#include "exercises/model/muscle_map.h"

#include <algorithm>
#include <optional>

#include "exercises/model/muscle_colours.h"
#include "ui_kit/palette.h"

namespace exercises {
namespace {

// One polygon of the figure; group none: head and hips, which nothing colours.
struct MapPart {
  std::optional<MuscleGroup> group;
  uint16_t first_point;
  uint16_t point_count;
  uint16_t first_triangle;
  uint16_t triangle_count;
};

#include "muscle_map.inc"

constexpr int16_t kFigureUnits = 36;
constexpr int16_t kFigureGap = 5;  // the mockup's size / 12, a figure being size * 0.6

bool has_group(std::span<const MuscleGroup> groups, MuscleGroup group) {
  return std::ranges::find(groups, group) != groups.end();
}

void add_figure(MuscleDrawing& drawing, std::span<const MapPart> parts, std::span<const ui_kit::VectorPoint> points,
                std::span<const std::array<uint16_t, 3>> triangles, int16_t left_units,
                std::span<const MuscleGroup> primary, std::span<const MuscleGroup> secondary, bool is_light) {
  const ui_kit::PaletteRgb& palette = is_light ? ui_kit::kLightRgb : ui_kit::kDarkRgb;
  const uint32_t outline_rgb = mix_rgb(palette.background, palette.label, 0.45);
  for (const MapPart& part : parts) {
    ui_kit::VectorShape shape{};
    shape.first_point = static_cast<uint16_t>(drawing.points.size());
    shape.point_count = part.point_count;
    shape.first_triangle = static_cast<uint16_t>(drawing.triangles.size());
    shape.triangle_count = part.triangle_count;
    shape.is_closed = true;
    shape.stroke = ui_kit::Ink::rgb;
    shape.stroke_rgb = outline_rgb;
    shape.width10 = 10;
    if (part.group && has_group(primary, *part.group)) {
      shape.fill = ui_kit::Ink::rgb;
      shape.fill_rgb = shape.stroke_rgb = get_group_rgb(*part.group, is_light);
    } else if (part.group && has_group(secondary, *part.group)) {
      shape.fill = ui_kit::Ink::rgb;
      shape.stroke_rgb = get_group_rgb(*part.group, is_light);
      shape.fill_rgb = mix_rgb(shape.stroke_rgb, palette.background, 0.5);
    }
    drawing.shapes.push_back(shape);
    for (const ui_kit::VectorPoint point : points.subspan(part.first_point, part.point_count)) {
      drawing.points.push_back({static_cast<int16_t>(point.x10 + left_units * 10), point.y10});
    }
    const auto own = triangles.subspan(part.first_triangle, part.triangle_count);
    drawing.triangles.insert(drawing.triangles.end(), own.begin(), own.end());
  }
}

}  // namespace

MuscleDrawing make_muscle_drawing(std::span<const MuscleGroup> primary, std::span<const MuscleGroup> secondary,
                                  BodyView view, bool is_light) {
  if (view == BodyView::automatic) {
    view = primary.empty() || is_front_view(primary.front()) ? BodyView::front : BodyView::back;
  }
  MuscleDrawing drawing;
  if (view != BodyView::back) {
    add_figure(drawing, kFrontParts, kFrontPoints, kFrontTriangles, 0, primary, secondary, is_light);
  }
  if (view != BodyView::front) {
    const int16_t left = view == BodyView::both ? kFigureUnits + kFigureGap : 0;
    add_figure(drawing, kBackParts, kBackPoints, kBackTriangles, left, primary, secondary, is_light);
    drawing.view_width = static_cast<int16_t>(left + kFigureUnits);
  }
  return drawing;
}

}  // namespace exercises
