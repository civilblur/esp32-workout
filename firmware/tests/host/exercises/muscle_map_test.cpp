#include <algorithm>
#include <vector>

#include <doctest/doctest.h>
#include "exercises/model/muscle_colours.h"
#include "exercises/model/muscle_map.h"

using exercises::BodyView;
using exercises::MuscleDrawing;
using exercises::MuscleGroup;
using ui_kit::Ink;

namespace {

MuscleDrawing draw(std::vector<MuscleGroup> primary, std::vector<MuscleGroup> secondary, BodyView view,
                   bool is_light = false) {
  return exercises::make_muscle_drawing(primary, secondary, view, is_light);
}

int count_filled(const MuscleDrawing& drawing, uint32_t rgb) {
  return static_cast<int>(std::ranges::count_if(drawing.shapes, [&](const ui_kit::VectorShape& shape) {
    return shape.fill == Ink::rgb && shape.fill_rgb == rgb;
  }));
}

void check_ranges(const MuscleDrawing& drawing) {
  for (const ui_kit::VectorShape& shape : drawing.shapes) {
    REQUIRE(shape.first_point + shape.point_count <= drawing.points.size());
    REQUIRE(shape.first_triangle + shape.triangle_count <= drawing.triangles.size());
    CHECK(shape.triangle_count >= 1);
    for (size_t i = 0; i < shape.triangle_count; ++i) {
      for (const uint16_t corner : drawing.triangles[shape.first_triangle + i]) CHECK(corner < shape.point_count);
    }
  }
}

}  // namespace

TEST_CASE("muscle_map.front_shows_every_front_part") {
  // Parts with two shapes are a left and right pair.
  const std::pair<MuscleGroup, int> parts[] = {
      {MuscleGroup::chest, 2},     {MuscleGroup::core, 1},     {MuscleGroup::biceps, 2}, {MuscleGroup::quads, 2},
      {MuscleGroup::shoulders, 2}, {MuscleGroup::forearms, 2}, {MuscleGroup::traps, 1},  {MuscleGroup::calves, 2}};
  for (const auto& [group, count] : parts) {
    CAPTURE(exercises::to_group_key(group));
    CHECK(count_filled(draw({group}, {}, BodyView::front), exercises::get_group_rgb(group, false)) == count);
  }
  // With the head and the hips, which no group colours: 16 outlined shapes.
  const MuscleDrawing bare = draw({}, {}, BodyView::front);
  CHECK(bare.shapes.size() == 16);
  for (const ui_kit::VectorShape& shape : bare.shapes) {
    CHECK(shape.fill == Ink::none);
    CHECK(shape.stroke == Ink::rgb);
    CHECK(shape.stroke_rgb == exercises::mix_rgb(0x0B1016, 0xF2F5F7, 0.45));
    CHECK(shape.width10 == 10);
    CHECK(shape.is_closed);
  }
  check_ranges(bare);
}

TEST_CASE("muscle_map.secondary_is_half_on_the_background_with_a_solid_outline") {
  const MuscleDrawing drawing = draw({MuscleGroup::chest}, {MuscleGroup::shoulders, MuscleGroup::chest},
                                     BodyView::front, true);
  const uint32_t blue = 0x0066E6;
  const uint32_t half = exercises::mix_rgb(blue, 0xFFFFFF, 0.5);
  CHECK(count_filled(drawing, half) == 2);
  for (const ui_kit::VectorShape& shape : drawing.shapes) {
    if (shape.fill == Ink::rgb && shape.fill_rgb == half) CHECK(shape.stroke_rgb == blue);
  }
  CHECK(count_filled(drawing, 0xE85500) == 2);  // chest stays primary
}

TEST_CASE("muscle_map.automatic_is_the_view_of_the_first_primary") {
  const MuscleDrawing back = draw({MuscleGroup::back, MuscleGroup::chest}, {}, BodyView::automatic);
  CHECK(back.shapes.size() == 14);
  CHECK(count_filled(back, exercises::get_group_rgb(MuscleGroup::back, false)) == 1);
  CHECK(count_filled(back, exercises::get_group_rgb(MuscleGroup::chest, false)) == 0);
  CHECK(draw({MuscleGroup::calves}, {}, BodyView::automatic).shapes.size() == 14);
  CHECK(draw({MuscleGroup::chest}, {}, BodyView::automatic).shapes.size() == 16);
  CHECK(draw({}, {}, BodyView::automatic).shapes.size() == 16);
  check_ranges(back);
}

TEST_CASE("muscle_map.both_is_front_and_back_side_by_side") {
  const MuscleDrawing one = draw({MuscleGroup::chest}, {}, BodyView::front);
  CHECK(one.get().view_units == 36);
  CHECK(one.get().view_width == 36);
  const MuscleDrawing both = draw({MuscleGroup::chest}, {}, BodyView::both);
  CHECK(both.shapes.size() == 30);
  CHECK(both.get().view_units == 36);
  CHECK(both.get().view_width == 36 + 5 + 36);  // the mockup's gap: size / 12, size = figure / 0.6
  for (const ui_kit::VectorPoint& point : both.points) {
    CHECK(point.x10 >= 0);
    CHECK(point.x10 <= 770);
    CHECK(point.y10 >= 0);
    CHECK(point.y10 <= 360);
  }
  CHECK(std::ranges::any_of(both.points, [](const ui_kit::VectorPoint& point) { return point.x10 > 410; }));
  check_ranges(both);
}
