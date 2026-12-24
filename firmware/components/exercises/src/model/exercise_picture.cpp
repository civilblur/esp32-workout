#include "exercises/model/exercise_picture.h"

namespace exercises {
namespace {

struct PictureEntry {
  std::string_view key;
  ui_kit::VectorDrawing drawing;
};

#include "exercise_pictures.inc"

}  // namespace

std::optional<ui_kit::VectorDrawing> get_exercise_picture(std::string_view key) {
  for (const PictureEntry& entry : kPictures) {
    if (entry.key == key) return entry.drawing;
  }
  return std::nullopt;
}

}  // namespace exercises
