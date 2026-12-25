#pragma once
// How to load one dumbbell for a weight (GLOSSARY "Dumbbell view", E9-E11a). Weights are per dumbbell, in grams.
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "session/model/equipment.h"

namespace session {

struct DumbbellLoad {
  int32_t loaded_g = 0;               // the handle and both sides
  std::vector<int32_t> side_chips_g;  // one side, heaviest first (nearest the grip)

  bool operator==(const DumbbellLoad&) const = default;
};

// A chip weight there are not enough of for all the dumbbells.
struct ChipShortage {
  int32_t chip_g = 0;
  int32_t needed = 0;
  int32_t owned = 0;

  bool operator==(const ChipShortage&) const = default;
};

struct DumbbellPlan {
  int32_t entered_g = 0;
  int32_t handle_g = 0;
  // The makeable load nearest the entered weight, however many chips are owned (a tie: lighter); made from the owned
  // chips when they can make it, with smaller ones if need be.
  DumbbellLoad ideal;
  std::vector<ChipShortage> shortages;  // what `ideal` needs beyond the owned chips, heaviest first
  // Another load the owned chips make: without shortages the nearest on the other side of the entered weight (none
  // when `ideal` is exact or there is none on that side), with shortages the nearest (a tie: lighter).
  std::optional<DumbbellLoad> other;
  bool is_other_lighter = false;  // than the entered weight
};

// None when fewer handles are owned than dumbbells. Chips are used in 250 g steps: a chip whose weight is not a
// positive multiple of 250 g is left out.
std::optional<DumbbellPlan> plan_dumbbell(int32_t entered_g, const Handle& handle, std::span<const WeightChip> chips,
                                          int32_t dumbbells);

}  // namespace session
