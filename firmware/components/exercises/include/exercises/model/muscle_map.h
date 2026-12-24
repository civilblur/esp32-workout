#pragma once
// The body map (GLOSSARY "Muscle icon"): MuscleIcon.dc.html's figure, coloured by the groups an exercise trains.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "exercises/model/muscle_group.h"
#include "ui_kit/vector_drawing.h"

namespace exercises {

// automatic: the view that holds the first primary group.
enum class BodyView { front, back, both, automatic };

// A figure is 36 x 36 units; `both` puts the front and the back 5 units apart.
struct MuscleDrawing {
  std::vector<ui_kit::VectorPoint> points;
  std::vector<std::array<uint16_t, 3>> triangles;
  std::vector<ui_kit::VectorShape> shapes;
  int16_t view_width = 36;

  // Points into this object.
  ui_kit::VectorDrawing get() const { return {36, points, triangles, shapes, view_width}; }
};

// Primary groups are solid in their colour; secondary ones half on the background with a solid outline; the rest
// outlined only.
MuscleDrawing make_muscle_drawing(std::span<const MuscleGroup> primary, std::span<const MuscleGroup> secondary,
                                  BodyView view, bool is_light);

}  // namespace exercises
