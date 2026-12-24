#pragma once
// The built-in exercise pictures (GLOSSARY "Exercise picture"), generated from ExercisePicture.dc.html.
#include <optional>
#include <string_view>

#include "ui_kit/vector_drawing.h"

namespace exercises {

// The picture of an Exercise::picture key (view 120), none for an unknown or empty one.
std::optional<ui_kit::VectorDrawing> get_exercise_picture(std::string_view key);

}  // namespace exercises
