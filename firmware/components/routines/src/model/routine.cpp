#include "routines/model/routine.h"

#include <algorithm>

namespace routines {

std::string get_variant_tag(const Routine& routine, int32_t variant_index) {
  return variant_index < 0 ? std::string{} : routine.short_name + std::to_string(variant_index + 1);
}

std::vector<SessionItem> get_session_items(const Routine& routine, int32_t variant_index) {
  std::vector<SessionItem> items;
  for (const RoutineEntry& entry : routine.entries) items.push_back({entry, false});
  if (variant_index < 0 || static_cast<size_t>(variant_index) >= routine.variants.size()) return items;

  const auto size = static_cast<int32_t>(items.size());
  const int32_t position = routine.variant_position < 0 ? size : std::min(routine.variant_position, size);
  std::vector<SessionItem> block;
  for (const RoutineEntry& entry : routine.variants[static_cast<size_t>(variant_index)]) block.push_back({entry, true});
  items.insert(items.begin() + position, block.begin(), block.end());
  return items;
}

}  // namespace routines
