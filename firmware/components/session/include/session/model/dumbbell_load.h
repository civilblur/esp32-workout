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
  std::vector<int32_t> side_plates_g;  // one side, heaviest first (nearest the grip)

  bool operator==(const DumbbellLoad&) const = default;
};

// A plate weight there are not enough of for all the dumbbells.
struct PlateShortage {
  int32_t plate_g = 0;
  int32_t needed = 0;
  int32_t owned = 0;

  bool operator==(const PlateShortage&) const = default;
};

struct DumbbellPlan {
  int32_t entered_g = 0;
  int32_t handle_g = 0;
  // The makeable load nearest the entered weight, however many plates are owned (a tie: lighter); made from the owned
  // plates when they can make it, with smaller ones if need be.
  DumbbellLoad ideal;
  std::vector<PlateShortage> shortages;  // what `ideal` needs beyond the owned plates, heaviest first
  // Another load the owned plates make: without shortages the nearest on the other side of the entered weight (none
  // when `ideal` is exact or there is none on that side), with shortages the nearest (a tie: lighter).
  std::optional<DumbbellLoad> other;
  bool is_other_lighter = false;  // than the entered weight
};

// None when fewer handles are owned than dumbbells. Plates are used in 250 g steps: a plate whose weight is not a
// positive multiple of 250 g is left out.
std::optional<DumbbellPlan> plan_dumbbell(int32_t entered_g, const Handle& handle, std::span<const WeightPlate> plates,
                                          int32_t dumbbells);

// The dumbbell view's - and + (GLOSSARY "Dumbbell view"): the next load the owned plates make for every dumbbell, lighter
// (direction < 0) or heavier (direction > 0) than entered_g, at most max_g. None: no such load (lighter than the bare
// handle, heavier than the plates make or than max_g), or too few handles.
std::optional<int32_t> find_next_load(int32_t entered_g, int32_t direction, const Handle& handle,
                                      std::span<const WeightPlate> plates, int32_t dumbbells, int32_t max_g);

// The sums' work (the tables' inner steps) since reset_load_work: the host tests pin its bound.
void reset_load_work();
int64_t get_load_work();

}  // namespace session
