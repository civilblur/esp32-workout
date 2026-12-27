// plan_dumbbell: see session/model/dumbbell_load.h.
#include "session/model/dumbbell_load.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>

namespace session {
namespace {

constexpr int32_t kStepG = 250;
constexpr int32_t kAnyNumber = std::numeric_limits<int32_t>::max();
constexpr int64_t kMostPlannedG = 1'000'000;  // past every weight the form takes: no table grows with a wrong one
constexpr size_t kMostPlateTypes = 32;  // the heaviest weights count; the work is steps × types at most

struct PlateType {
  int32_t steps = 0;  // its weight in kStepG
  int32_t owned = 0;
};

// How many plates of each type make one side, heaviest type first.
struct Side {
  int32_t plates = 0;
  std::vector<int32_t> per_type;
};

// Fewer plates; with as many, the heavier ones.
bool is_better(const Side& a, const Side& b) {
  return a.plates != b.plates ? a.plates < b.plates : a.per_type > b.per_type;
}

// The best side for every sum up to max_steps (none: the plates can't make it), limits[i] plates of types[i] at most.
std::vector<std::optional<Side>> make_sides(const std::vector<PlateType>& types, const std::vector<int32_t>& limits,
                                            int32_t max_steps) {
  std::vector<std::optional<Side>> sides(static_cast<size_t>(max_steps) + 1);
  sides[0] = Side{0, std::vector<int32_t>(types.size(), 0)};
  for (size_t type = 0; type < types.size(); ++type) {
    const int32_t steps = types[type].steps;
    // From the top, so sides[sum - n * steps] does not hold this type yet.
    for (int32_t sum = max_steps; sum >= steps; --sum) {
      for (int32_t n = 1; n <= std::min<int32_t>(limits[type], sum / steps); ++n) {
        const std::optional<Side>& rest = sides[static_cast<size_t>(sum - n * steps)];
        if (!rest) continue;
        Side with = *rest;
        with.plates += n;
        with.per_type[type] = n;
        std::optional<Side>& best = sides[static_cast<size_t>(sum)];
        if (!best || is_better(with, *best)) best = std::move(with);
      }
    }
  }
  return sides;
}

DumbbellLoad make_load(int32_t handle_g, const std::vector<PlateType>& types, const Side& side, int32_t steps) {
  DumbbellLoad load{.loaded_g = handle_g + 2 * steps * kStepG, .side_plates_g = {}};
  for (size_t type = 0; type < types.size(); ++type) {
    load.side_plates_g.insert(load.side_plates_g.end(), static_cast<size_t>(side.per_type[type]),
                             types[type].steps * kStepG);
  }
  return load;
}

// The load nearest entered_g among those `is_wanted` accepts; a tie: the lighter.
std::optional<DumbbellLoad> find_nearest(int32_t entered_g, int32_t handle_g, const std::vector<PlateType>& types,
                                         const std::vector<std::optional<Side>>& sides,
                                         const std::function<bool(int32_t)>& is_wanted) {
  std::optional<DumbbellLoad> nearest;
  for (size_t steps = 0; steps < sides.size(); ++steps) {
    if (!sides[steps]) continue;
    const int32_t loaded_g = handle_g + 2 * static_cast<int32_t>(steps) * kStepG;
    if (!is_wanted(loaded_g)) continue;
    // Loads rise with steps, so only a nearer one replaces a lighter one.
    if (nearest && std::abs(int64_t{loaded_g} - entered_g) >= std::abs(int64_t{nearest->loaded_g} - entered_g)) continue;
    nearest = make_load(handle_g, types, *sides[steps], static_cast<int32_t>(steps));
  }
  return nearest;
}

// Each usable plate weight in kStepG and how many are owned, heaviest first, at most kMostPlateTypes of them (the
// lightest go). A weight that is no positive multiple of kStepG, or past what a plate can be, is left out; counts add up
// without wrapping.
std::map<int32_t, int32_t, std::greater<>> collect_owned(std::span<const WeightPlate> plates) {
  std::map<int32_t, int32_t, std::greater<>> owned;
  for (const WeightPlate& plate : plates) {
    if (plate.is_hidden || plate.weight_g <= 0 || plate.weight_g > kMaxPlateWeightG || plate.weight_g % kStepG != 0) {
      continue;
    }
    int32_t& count = owned[plate.weight_g / kStepG];
    count = static_cast<int32_t>(
        std::min<int64_t>(int64_t{count} + std::max<int32_t>(plate.count, 0), std::numeric_limits<int32_t>::max()));
    if (owned.size() > kMostPlateTypes) owned.erase(std::prev(owned.end()));
  }
  return owned;
}

// How many of count a side of each of `dumbbells` dumbbells gets (none at all is one dumbbell).
int32_t share_per_side(int32_t count, int32_t dumbbells) {
  return static_cast<int32_t>(int64_t{count} / (int64_t{2} * std::max<int32_t>(dumbbells, 1)));
}

}  // namespace

std::optional<DumbbellPlan> plan_dumbbell(int32_t entered_g, const Handle& handle, std::span<const WeightPlate> plates,
                                          int32_t dumbbells) {
  dumbbells = std::max<int32_t>(dumbbells, 1);
  if (handle.count < dumbbells) return std::nullopt;
  const int32_t handle_g = std::clamp<int32_t>(handle.weight_g, 0, kMaxHandleWeightG);  // as decode_handle holds it

  const auto owned = collect_owned(plates);  // steps -> count, heaviest first
  std::vector<PlateType> types;
  std::vector<int32_t> any, per_dumbbell_side;
  for (const auto& [steps, count] : owned) {
    types.push_back({steps, count});
    any.push_back(kAnyNumber);
    per_dumbbell_side.push_back(share_per_side(count, dumbbells));
  }

  // The first sum past the entered weight is within one heaviest plate of it, with owned plates as with any number.
  const auto target = static_cast<int32_t>(
      std::clamp<int64_t>(int64_t{entered_g} - handle_g, 0, kMostPlannedG) / (2 * kStepG));
  const int32_t max_steps = types.empty() ? 0 : target + 1 + types.front().steps;

  DumbbellPlan plan{.entered_g = entered_g, .handle_g = handle_g, .ideal = {}, .shortages = {}, .other = {}};
  const auto every = [](int32_t) { return true; };
  // The handle alone is always makeable, so there is a nearest load.
  plan.ideal = *find_nearest(entered_g, handle_g, types, make_sides(types, any, max_steps), every);
  const auto sides = make_sides(types, per_dumbbell_side, max_steps);
  // The owned plates may make the same load with smaller ones: then that is the load, and nothing is short (E7).
  const int32_t ideal_steps = (plan.ideal.loaded_g - handle_g) / (2 * kStepG);
  if (const std::optional<Side>& owned_side = sides[static_cast<size_t>(ideal_steps)]) {
    plan.ideal = make_load(handle_g, types, *owned_side, ideal_steps);
  }
  for (const PlateType& type : types) {
    const int32_t per_side = static_cast<int32_t>(
        std::ranges::count(plan.ideal.side_plates_g, type.steps * kStepG));
    const int64_t needed = int64_t{2} * dumbbells * per_side;
    if (needed > type.owned) {
      plan.shortages.push_back({type.steps * kStepG,
                                static_cast<int32_t>(std::min<int64_t>(needed, std::numeric_limits<int32_t>::max())),
                                type.owned});
    }
  }

  if (!plan.shortages.empty()) {
    plan.other = find_nearest(entered_g, handle_g, types, sides, every);
  } else if (plan.ideal.loaded_g != entered_g) {
    const bool wants_heavier = plan.ideal.loaded_g < entered_g;
    plan.other = find_nearest(entered_g, handle_g, types, sides, [&](int32_t loaded_g) {
      return wants_heavier ? loaded_g > entered_g : loaded_g < entered_g;
    });
  }
  plan.is_other_lighter = plan.other && plan.other->loaded_g < entered_g;
  return plan;
}

std::optional<int32_t> find_next_load(int32_t entered_g, int32_t direction, const Handle& handle,
                                      std::span<const WeightPlate> plates, int32_t dumbbells, int32_t max_g) {
  dumbbells = std::max<int32_t>(dumbbells, 1);
  const int32_t handle_g = std::clamp<int32_t>(handle.weight_g, 0, kMaxHandleWeightG);  // as decode_handle holds it
  if (handle.count < dumbbells || direction == 0 || handle_g > max_g || handle.weight_g > max_g) return std::nullopt;
  const auto owned = collect_owned(plates);  // steps -> count, heaviest first
  std::vector<PlateType> types;
  std::vector<int32_t> per_dumbbell_side;
  int64_t most = 0;  // a side with every owned plate it can have, in steps
  for (const auto& [steps, count] : owned) {
    types.push_back({steps, count});
    per_dumbbell_side.push_back(share_per_side(count, dumbbells));
    most += int64_t{steps} * per_dumbbell_side.back();
  }
  // No side past max_g: the table never has more than max_g / (2 × kStepG) + 1 entries.
  const int64_t cap = std::max<int64_t>(0, (int64_t{max_g} - handle_g) / (2 * kStepG));
  const auto most_steps = static_cast<int32_t>(std::clamp<int64_t>(most, 0, cap));
  const std::vector<std::optional<Side>> sides = make_sides(types, per_dumbbell_side, most_steps);
  // The sides the plates make, as loads, from the bare handle up: the nearest past entered_g.
  std::optional<int32_t> next;
  for (int32_t steps = 0; steps <= most_steps; ++steps) {
    if (!sides[static_cast<size_t>(steps)]) continue;
    const int32_t loaded_g = handle_g + 2 * steps * kStepG;
    if (loaded_g > max_g) break;
    if (direction > 0 && loaded_g > entered_g) return loaded_g;
    if (direction < 0 && loaded_g < entered_g) next = loaded_g;
  }
  return direction < 0 ? next : std::nullopt;
}

}  // namespace session
