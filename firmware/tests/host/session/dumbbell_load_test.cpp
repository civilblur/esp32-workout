#include <vector>

#include "doctest/doctest.h"
#include "session/model/dumbbell_load.h"

using session::ChipShortage;
using session::DumbbellLoad;
using session::plan_dumbbell;

namespace {

// The seeds' handle (1.25 kg, 2 owned) and chips (2.5 kg x 4, 0.5 kg x 8).
const session::Handle kHandle = session::make_seed_handles().at(0);
const std::vector<session::WeightChip> kChips = session::make_seed_chips();

std::vector<session::WeightChip> with_small_chips(int32_t count) {
  auto chips = kChips;
  for (auto& chip : chips) {
    if (chip.weight_g == 500) chip.count = count;
  }
  return chips;
}

}  // namespace

TEST_CASE("dumbbell_load: the nearest load, its chips, and the other side") {
  const auto plan = plan_dumbbell(8000, kHandle, kChips, 2);
  REQUIRE(plan);
  CHECK(plan->entered_g == 8000);
  CHECK(plan->handle_g == 1250);
  CHECK(plan->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(plan->shortages.empty());
  CHECK(plan->other == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: not enough chips") {
  const auto plan = plan_dumbbell(8000, kHandle, with_small_chips(6), 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(plan->shortages == std::vector<ChipShortage>{{500, 8, 6}});
  CHECK(plan->other == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: a tie goes to the lighter load") {
  const auto plan = plan_dumbbell(7750, kHandle, kChips, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{7250, {2500, 500}});
  CHECK(plan->other == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK_FALSE(plan->is_other_lighter);
}

TEST_CASE("dumbbell_load: an exact weight has no other load") {
  const auto plan = plan_dumbbell(8250, kHandle, kChips, 2);
  REQUIRE(plan);
  CHECK(plan->ideal.loaded_g == 8250);
  CHECK_FALSE(plan->other);
}

TEST_CASE("dumbbell_load: below the handle, the handle alone") {
  const auto plan = plan_dumbbell(1000, kHandle, kChips, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{1250, {}});
  CHECK(plan->shortages.empty());
  CHECK_FALSE(plan->other);
}

TEST_CASE("dumbbell_load: fewest chips, a tie to the heavier chips") {
  const std::vector<session::WeightChip> chips{{.weight_g = 500, .count = 20},
                                               {.weight_g = 1500, .count = 20},
                                               {.weight_g = 1000, .count = 20},
                                               {.weight_g = 2000, .count = 20}};
  // 3 kg a side: 2 + 1, not 1.5 + 1.5.
  CHECK(plan_dumbbell(7250, kHandle, chips, 2)->ideal.side_chips_g == std::vector<int32_t>{2000, 1000});
}

TEST_CASE("dumbbell_load: not enough handles") {
  auto handle = kHandle;
  handle.count = 1;
  CHECK_FALSE(plan_dumbbell(8000, handle, kChips, 2));
  CHECK(plan_dumbbell(8000, handle, kChips, 1));
}

TEST_CASE("dumbbell_load: no chips, and hidden ones do not count") {
  CHECK(plan_dumbbell(8000, kHandle, {}, 2)->ideal == DumbbellLoad{1250, {}});
  auto chips = kChips;
  for (auto& chip : chips) chip.is_hidden = true;
  CHECK(plan_dumbbell(8000, kHandle, chips, 2)->ideal == DumbbellLoad{1250, {}});
}

TEST_CASE("dumbbell_load: smaller owned chips that make the nearest load are no shortage") {
  auto chips = with_small_chips(28);
  for (auto& chip : chips) {
    if (chip.weight_g == 2500) chip.count = 0;
  }
  const auto plan = plan_dumbbell(8000, kHandle, chips, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{8250, {500, 500, 500, 500, 500, 500, 500}});
  CHECK(plan->shortages.empty());
  CHECK(plan->other == DumbbellLoad{7250, {500, 500, 500, 500, 500, 500}});
  CHECK(plan->is_other_lighter);

  for (auto& chip : chips) {
    if (chip.weight_g == 500) chip.count = 20;
  }
  const auto one = plan_dumbbell(8000, kHandle, chips, 1);  // twenty are enough for one dumbbell
  REQUIRE(one);
  CHECK(one->ideal == plan->ideal);
  CHECK(one->shortages.empty());
  // Not for two: the chips it would take with any number of each are named short.
  const auto two = plan_dumbbell(8000, kHandle, chips, 2);
  REQUIRE(two);
  CHECK(two->ideal == DumbbellLoad{8250, {2500, 500, 500}});
  CHECK(two->shortages == std::vector<ChipShortage>{{2500, 4, 0}});
}
