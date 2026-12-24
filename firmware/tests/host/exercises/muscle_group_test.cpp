#include "exercises/model/muscle_group.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using exercises::MuscleGroup;

namespace {

std::vector<MuscleGroup> all_groups() {
  std::vector<MuscleGroup> groups;
  for (int i = 0; i < exercises::kMuscleGroupCount; ++i) groups.push_back(static_cast<MuscleGroup>(i));
  return groups;
}

}  // namespace

TEST_CASE("muscle_group.keys") {
  std::string keys;
  for (const MuscleGroup group : all_groups()) {
    keys += std::string(exercises::to_group_key(group)) + ' ';
    CHECK(exercises::parse_group_key(exercises::to_group_key(group)) == group);
  }
  CHECK(keys == "chest back shoulders biceps triceps forearms core quads hamstrings glutes calves traps ");
  CHECK(exercises::parse_group_key("core") == MuscleGroup::core);
  CHECK_FALSE(exercises::parse_group_key("abs").has_value());
}

TEST_CASE("muscle_group.pairs_and_front_view") {
  int synergistic = 0;
  int antagonistic = 0;
  std::string front;
  for (const MuscleGroup a : all_groups()) {
    if (exercises::is_front_view(a)) front += std::string(exercises::to_group_key(a)) + ' ';
    for (const MuscleGroup b : all_groups()) {
      synergistic += exercises::is_synergistic(a, b) ? 1 : 0;
      antagonistic += exercises::is_antagonistic(a, b) ? 1 : 0;
    }
  }
  CHECK(synergistic == 4);  // two pairs, both ways
  CHECK(antagonistic == 4);
  CHECK(exercises::is_synergistic(MuscleGroup::chest, MuscleGroup::triceps));
  CHECK(exercises::is_synergistic(MuscleGroup::biceps, MuscleGroup::back));
  CHECK_FALSE(exercises::is_synergistic(MuscleGroup::chest, MuscleGroup::back));
  CHECK(exercises::is_antagonistic(MuscleGroup::biceps, MuscleGroup::triceps));
  CHECK(exercises::is_antagonistic(MuscleGroup::back, MuscleGroup::chest));
  CHECK(front == "chest shoulders biceps forearms core quads ");
}
