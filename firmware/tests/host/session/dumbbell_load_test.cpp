#include <vector>

#include "doctest/doctest.h"
#include "session/model/dumbbell_load.h"

using session::PlateShortage;
using session::DumbbellLoad;
using session::plan_dumbbell;

namespace {

// The seeds' handle (1.25 kg, 2 owned) and plates (2.5 kg x 4, 0.5 kg x 8).
const session::Handle kHandle = session::make_seed_handles().at(0);
const std::vector<session::WeightPlate> kPlates = session::make_seed_plates();

std::vector<session::WeightPlate> with_small_plates(int32_t count) {
  auto plates = kPlates;
  for (auto& plate : plates) {
    if (plate.weight_g == 500) plate.count = count;
  }
  return plates;
}

}  // namespace

TEST_CASE("dumbbell_load: the nearest load, its plates, and the other side") {
  const auto plan = plan_dumbbell(8000, kHandle, kPlates, 2);
  REQUIRE(plan);
  CHECK(plan->entered_g == 8000);
  CHECK(plan->handle_g == 1250);
  CHECK(plan->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(plan->shortages.empty());
  CHECK(plan->other == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: not enough plates") {
  const auto plan = plan_dumbbell(8000, kHandle, with_small_plates(6), 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(plan->shortages == std::vector<PlateShortage>{{500, 8, 6}});
  CHECK(plan->other == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: a tie goes to the lighter load") {
  const auto plan = plan_dumbbell(7750, kHandle, kPlates, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->other == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK_FALSE(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: an exact weight has no other load") {
  const auto plan = plan_dumbbell(8250, kHandle, kPlates, 2);
  REQUIRE(plan);
  CHECK(plan->ideal.loaded_g == 8250);
  CHECK_FALSE(plan->other);
}

TEST_CASE("dumbbell_load: below the handle, the handle alone") {
  const auto plan = plan_dumbbell(1000, kHandle, kPlates, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{1250, {}});
  CHECK(plan->shortages.empty());
  CHECK_FALSE(plan->other);
}

TEST_CASE("dumbbell_load: fewest plates, a tie to the heavier plates") {
  const std::vector<session::WeightPlate> plates{{.weight_g = 500, .count = 20},
                                               {.weight_g = 1500, .count = 20},
                                               {.weight_g = 1000, .count = 20},
                                               {.weight_g = 2000, .count = 20}};
  // 3 kg a side: 2 + 1, not 1.5 + 1.5.
  CHECK(plan_dumbbell(7250, kHandle, plates, 2)->ideal.side_plates_g == std::vector<int32_t>{2000, 1000});
}

TEST_CASE("dumbbell_load: not enough handles") {
  auto handle = kHandle;
  handle.count = 1;
  CHECK_FALSE(plan_dumbbell(8000, handle, kPlates, 2));
  CHECK(plan_dumbbell(8000, handle, kPlates, 1));
}

TEST_CASE("dumbbell_load: no plates, and hidden ones do not count") {
  CHECK(plan_dumbbell(8000, kHandle, {}, 2)->ideal == DumbbellLoad{1250, {}});
  auto plates = kPlates;
  for (auto& plate : plates) plate.is_hidden = true;
  CHECK(plan_dumbbell(8000, kHandle, plates, 2)->ideal == DumbbellLoad{1250, {}});
}

TEST_CASE("dumbbell_load: smaller owned plates that make the nearest load are no shortage") {
  auto plates = with_small_plates(28);
  for (auto& plate : plates) {
    if (plate.weight_g == 2500) plate.count = 0;
  }
  const auto plan = plan_dumbbell(8000, kHandle, plates, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{8250, {500, 500, 500, 500, 500, 500, 500}});
  CHECK(plan->shortages.empty());
  CHECK(plan->other == DumbbellLoad{7250, {500, 500, 500, 500, 500, 500}});
  CHECK(plan->is_other_lighter);

  for (auto& plate : plates) {
    if (plate.weight_g == 500) plate.count = 20;
  }
  const auto one = plan_dumbbell(8000, kHandle, plates, 1);  // twenty are enough for one dumbbell
  REQUIRE(one);
  CHECK(one->ideal == plan->ideal);
  CHECK(one->shortages.empty());
  // Not for two: the plates it would take with any number of each are named short.
  const auto two = plan_dumbbell(8000, kHandle, plates, 2);
  REQUIRE(two);
  CHECK(two->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(two->shortages == std::vector<PlateShortage>{{2500, 4, 0}});
}
