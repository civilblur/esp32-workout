#include "exercises/model/muscle_colours.h"

#include <cmath>

#include "ui_kit/palette.h"

namespace exercises {
namespace {

// The hue a group wears.
constexpr ui_kit::HueRgb get_hue(MuscleGroup group) {
  switch (group) {
    case MuscleGroup::shoulders:
    case MuscleGroup::traps:
      return ui_kit::kHueBlue;
    case MuscleGroup::chest:
    case MuscleGroup::back:
      return ui_kit::kHueOrange;
    case MuscleGroup::core:
    case MuscleGroup::glutes:
      return ui_kit::kHueViolet;
    case MuscleGroup::forearms:
    case MuscleGroup::calves:
      return ui_kit::kHueYellow;
    case MuscleGroup::biceps:
    case MuscleGroup::triceps:
      return ui_kit::kHueMagenta;
    case MuscleGroup::quads:
    case MuscleGroup::hamstrings:
      return ui_kit::kHueGreen;
  }
  return ui_kit::kHueBlue;
}

}  // namespace

uint32_t mix_rgb(uint32_t from, uint32_t to, double t) {
  uint32_t mixed = 0;
  for (const int shift : {16, 8, 0}) {
    const double a = (from >> shift) & 0xFF;
    const double b = (to >> shift) & 0xFF;
    mixed |= static_cast<uint32_t>(std::floor(a + (b - a) * t + 0.5)) << shift;
  }
  return mixed;
}

uint32_t get_group_rgb(MuscleGroup group, bool is_light) {
  const ui_kit::HueRgb hue = get_hue(group);
  const uint32_t rgb = is_light ? hue.light : hue.dark;
  if (is_front_view(group)) return rgb;
  return mix_rgb(rgb, (is_light ? ui_kit::kLightRgb : ui_kit::kDarkRgb).label, 0.3);
}

}  // namespace exercises
