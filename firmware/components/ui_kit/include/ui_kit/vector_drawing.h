#pragma once
// A drawing as vector data (the exercise pictures and the muscle map): data only, no LVGL, so pure model code can make
// one. make_vector_drawing (widgets.h) draws it.
#include <array>
#include <cstdint>
#include <span>

namespace ui_kit {

// What a shape is painted with: a role that follows the palette, or (rgb) a colour of its own.
enum class Ink : uint8_t {
  none,
  background,
  text,
  ghost,  // the text colour at 55 % on the background
  line,   // the separator
  accent,
  accent_fill,
  grid,  // the accent at 10 % on the background
  rgb,   // the shape's fill_rgb / stroke_rgb
};

// Tenths of a unit of the drawing's view.
struct VectorPoint {
  int16_t x10;
  int16_t y10;
};

struct VectorShape {
  uint16_t first_point;
  uint16_t point_count;
  uint16_t first_triangle;
  uint16_t triangle_count;
  bool is_closed;  // the outline returns to the first point
  Ink fill;
  Ink stroke;
  uint32_t fill_rgb;
  uint32_t stroke_rgb;
  uint8_t width10;     // the outline, in tenths of a unit
  uint8_t dash_on10;   // 0: solid
  uint8_t dash_off10;
  bool is_round_cap;  // else butt
};

// Shapes are drawn in order: each one's triangles filled, then its outline stroked. A triangle's corners count from
// its shape's first_point.
struct VectorDrawing {
  int16_t view_units;  // the view's height, and its width unless view_width says otherwise
  std::span<const VectorPoint> points;
  std::span<const std::array<uint16_t, 3>> triangles;
  std::span<const VectorShape> shapes;
  int16_t view_width = 0;  // 0: view_units (a square)
};

}  // namespace ui_kit
