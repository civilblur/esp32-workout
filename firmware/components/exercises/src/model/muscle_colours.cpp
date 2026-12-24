#include "exercises/model/muscle_colours.h"

#include <cmath>

#include "ui_kit/palette.h"

namespace exercises {
namespace {

// The front group of the hue a group wears.
struct Hue {
  uint32_t dark;
  uint32_t light;
};
constexpr Hue kBlue{0x3D9BFF, 0x0066E6};
constexpr Hue kOrange{0xFF6F1F, 0xE85500};
constexpr Hue kViolet{0xA58CFF, 0x5B2EE6};
constexpr Hue kYellow{0xFFBF1A, 0xC98500};
constexpr Hue kMagenta{0xFF4D9A, 0xC8006A};
constexpr Hue kGreen{0x26D158, 0x00A832};

constexpr Hue get_hue(MuscleGroup group) {
  switch (group) {
    case MuscleGroup::shoulders:
    case MuscleGroup::traps:
      return kBlue;
    case MuscleGroup::chest:
    case MuscleGroup::back:
      return kOrange;
    case MuscleGroup::core:
    case MuscleGroup::glutes:
      return kViolet;
    case MuscleGroup::forearms:
    case MuscleGroup::calves:
      return kYellow;
    case MuscleGroup::biceps:
    case MuscleGroup::triceps:
      return kMagenta;
    case MuscleGroup::quads:
    case MuscleGroup::hamstrings:
      return kGreen;
  }
  return kBlue;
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
  const Hue hue = get_hue(group);
  const uint32_t rgb = is_light ? hue.light : hue.dark;
  if (is_front_view(group)) return rgb;
  return mix_rgb(rgb, (is_light ? ui_kit::kLightRgb : ui_kit::kDarkRgb).label, 0.3);
}

}  // namespace exercises
