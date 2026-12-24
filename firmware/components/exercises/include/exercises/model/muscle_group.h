#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace exercises {

// The protocol's 12 keys, in its order.
enum class MuscleGroup : uint8_t {
  chest,
  back,
  shoulders,
  biceps,
  triceps,
  forearms,
  core,
  quads,
  hamstrings,
  glutes,
  calves,
  traps,
};

inline constexpr int32_t kMuscleGroupCount = 12;

std::string_view to_group_key(MuscleGroup group);
std::optional<MuscleGroup> parse_group_key(std::string_view key);

bool is_synergistic(MuscleGroup a, MuscleGroup b);   // chest + triceps, back + biceps
bool is_antagonistic(MuscleGroup a, MuscleGroup b);  // chest + back, biceps + triceps
bool is_front_view(MuscleGroup group);               // drawn on the body's front

}  // namespace exercises
