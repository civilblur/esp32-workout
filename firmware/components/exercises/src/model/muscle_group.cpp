#include "exercises/model/muscle_group.h"

#include <array>

namespace exercises {
namespace {

constexpr std::array<std::string_view, kMuscleGroupCount> kKeys{
    "chest", "back", "shoulders", "biceps", "triceps", "forearms",
    "core",  "quads", "hamstrings", "glutes", "calves", "traps"};

constexpr bool is_pair(MuscleGroup a, MuscleGroup b, MuscleGroup first, MuscleGroup second) {
  return (a == first && b == second) || (a == second && b == first);
}

}  // namespace

std::string_view to_group_key(MuscleGroup group) { return kKeys[static_cast<size_t>(group)]; }

std::optional<MuscleGroup> parse_group_key(std::string_view key) {
  for (size_t i = 0; i < kKeys.size(); ++i) {
    if (kKeys[i] == key) return static_cast<MuscleGroup>(i);
  }
  return std::nullopt;
}

bool is_synergistic(MuscleGroup a, MuscleGroup b) {
  return is_pair(a, b, MuscleGroup::chest, MuscleGroup::triceps) ||
         is_pair(a, b, MuscleGroup::back, MuscleGroup::biceps);
}

bool is_antagonistic(MuscleGroup a, MuscleGroup b) {
  return is_pair(a, b, MuscleGroup::chest, MuscleGroup::back) ||
         is_pair(a, b, MuscleGroup::biceps, MuscleGroup::triceps);
}

bool is_front_view(MuscleGroup group) {
  switch (group) {
    case MuscleGroup::chest:
    case MuscleGroup::core:
    case MuscleGroup::biceps:
    case MuscleGroup::quads:
    case MuscleGroup::shoulders:
    case MuscleGroup::forearms:
      return true;
    default:
      return false;
  }
}

}  // namespace exercises
