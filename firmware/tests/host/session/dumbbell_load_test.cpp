#include <algorithm>
#include <limits>
#include <optional>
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

TEST_CASE("dumbbell_load: the next load the owned plates make, lighter or heavier than the weight entered") {
  using session::find_next_load;
  constexpr int32_t kMax = 500'000;
  // Two dumbbells, so a side has one 2.5 and two 0.5s at most: 1.25, 2.25, 3.25, 6.25, 7.25 and 8.25 kg.
  CHECK(find_next_load(8000, 1, kHandle, kPlates, 2, kMax) == 8250);  // what 8 kg loads, in one tap
  CHECK(find_next_load(8000, -1, kHandle, kPlates, 2, kMax) == 7250);
  CHECK(find_next_load(7250, 1, kHandle, kPlates, 2, kMax) == 8250);
  CHECK(find_next_load(7250, -1, kHandle, kPlates, 2, kMax) == 6250);
  CHECK(find_next_load(6250, -1, kHandle, kPlates, 2, kMax) == 3250);
  CHECK(find_next_load(3250, 1, kHandle, kPlates, 2, kMax) == 6250);
  CHECK(find_next_load(2250, -1, kHandle, kPlates, 2, kMax) == 1250);
  // Past what the plates make (a weight from the form): back down to the heaviest they make, nothing heavier.
  CHECK(find_next_load(9250, -1, kHandle, kPlates, 2, kMax) == 8250);
  CHECK_FALSE(find_next_load(9250, 1, kHandle, kPlates, 2, kMax));
  CHECK_FALSE(find_next_load(8250, 1, kHandle, kPlates, 2, kMax));
  // One dumbbell has every plate to itself.
  CHECK(find_next_load(8250, 1, kHandle, kPlates, 1, kMax) == 9250);
}

TEST_CASE("dumbbell_load: no next load past the bare handle, past the most, or without handles") {
  using session::find_next_load;
  constexpr int32_t kMax = 500'000;
  CHECK_FALSE(find_next_load(1250, -1, kHandle, kPlates, 2, kMax));
  CHECK_FALSE(find_next_load(1000, -1, kHandle, kPlates, 2, kMax));
  CHECK(find_next_load(1000, 1, kHandle, kPlates, 2, kMax) == 1250);  // the bare handle
  CHECK(find_next_load(0, 1, kHandle, kPlates, 2, kMax) == 1250);
  CHECK_FALSE(find_next_load(6250, 1, kHandle, kPlates, 2, 7000));
  CHECK(find_next_load(6250, 1, kHandle, kPlates, 2, 7250) == 7250);
  // No plates: the bare handle is the one load.
  CHECK_FALSE(find_next_load(8000, 1, kHandle, {}, 2, kMax));
  CHECK(find_next_load(8000, -1, kHandle, {}, 2, kMax) == 1250);
  session::Handle one = kHandle;
  one.count = 1;
  CHECK_FALSE(find_next_load(8000, 1, one, kPlates, 2, kMax));
}

TEST_CASE("dumbbell_load: big plates only, the next load is a plate a side away") {
  using session::find_next_load;
  auto big = kPlates;
  std::erase_if(big, [](const session::WeightPlate& plate) { return plate.weight_g == 500; });
  CHECK(find_next_load(1250, 1, kHandle, big, 2, 500'000) == 6250);
  CHECK(find_next_load(6250, -1, kHandle, big, 2, 500'000) == 1250);
  CHECK(find_next_load(4000, 1, kHandle, big, 2, 500'000) == 6250);
  CHECK_FALSE(find_next_load(6250, 1, kHandle, big, 2, 500'000));  // one 2.5 a side is all four
}

// A synced plate record may hold any number: the board must not build a table that large (security review).
TEST_CASE("dumbbell_load: a huge plate count or weight builds no huge table") {
  using session::find_next_load;
  using session::plan_dumbbell;
  constexpr int32_t kMax = 500'000;
  auto many = kPlates;
  for (auto& plate : many) plate.count = std::numeric_limits<int32_t>::max();
  many.push_back(many.back());  // two records of the same weight: their sum saturates, never wraps
  CHECK(find_next_load(8000, 1, kHandle, many, 2, kMax) == 8250);
  CHECK(find_next_load(kMax, 1, kHandle, many, 2, kMax) == std::nullopt);
  CHECK(find_next_load(kMax + 1000, -1, kHandle, many, 2, kMax) == 499'250);  // 1.25 + 2 x 249: the most under kMax
  REQUIRE(plan_dumbbell(8000, kHandle, many, 2));

  auto heavy = kPlates;
  heavy.push_back({.id = {}, .weight_g = 2'000'000'000, .count = 4, .is_hidden = false, .other_keys = "{}"});
  CHECK(find_next_load(8000, 1, kHandle, heavy, 2, kMax) == 8250);  // a plate past every load is left out
  const auto plan = plan_dumbbell(std::numeric_limits<int32_t>::max(), kHandle, heavy, 2);
  REQUIRE(plan);
  CHECK(std::ranges::count(plan->ideal.side_plates_g, 2'000'000'000) == 0);
}

TEST_CASE("dumbbell_load: a handle heavier than the most has no next load") {
  session::Handle huge = kHandle;
  huge.weight_g = 600'000;
  CHECK_FALSE(session::find_next_load(0, 1, huge, kPlates, 2, 500'000));
  CHECK_FALSE(session::find_next_load(700'000, -1, huge, kPlates, 2, 500'000));
}

TEST_CASE("dumbbell_load: a negative handle weight builds no table past max_g") {
  session::Handle negative = kHandle;
  negative.weight_g = std::numeric_limits<int32_t>::min();
  auto many = kPlates;
  for (auto& plate : many) plate.count = session::kMaxPlateCount;
  // Loads start at 0 then: the heaviest the 0.5s make under 500 kg is 499.5 a side x 2 ... within the cap, not past it.
  const auto next = session::find_next_load(500'000, -1, negative, many, 2, 500'000);
  REQUIRE(next);
  CHECK(*next <= 500'000);
  CHECK(session::plan_dumbbell(8000, negative, many, 2));
}

TEST_CASE("dumbbell_load: a huge or zero dumbbell count divides safely") {
  session::Handle plenty = kHandle;
  plenty.count = std::numeric_limits<int32_t>::max();
  const int32_t huge = std::numeric_limits<int32_t>::max();
  // So many dumbbells share the plates that none is left a side: the bare handle only.
  const auto plan = session::plan_dumbbell(8000, plenty, kPlates, huge);
  REQUIRE(plan);
  CHECK_FALSE(plan->shortages.empty());
  CHECK(session::find_next_load(8000, 1, plenty, kPlates, huge, 500'000) == std::nullopt);
  CHECK(session::find_next_load(8000, -1, plenty, kPlates, huge, 500'000) == 1250);
  // Zero is one dumbbell.
  CHECK(session::find_next_load(8250, 1, kHandle, kPlates, 0, 500'000) == 9250);
  CHECK(session::plan_dumbbell(8000, kHandle, kPlates, 0));
}

TEST_CASE("dumbbell_load: past 32 plate weights the lightest are left out") {
  std::vector<session::WeightPlate> plates;
  for (int32_t step = 1; step <= 100; ++step) {
    plates.push_back({.id = {}, .weight_g = step * 250, .count = 4, .is_hidden = false, .other_keys = "{}"});
  }
  // The 32 heaviest are 17.25 to 25 kg: the lightest load past the bare handle has one 17.25 a side.
  CHECK(session::find_next_load(1250, 1, kHandle, plates, 2, 500'000) == 1250 + 2 * 17'250);
  CHECK(session::plan_dumbbell(8000, kHandle, plates, 2));
}

// The worst plate set the record limits let through: 32 light weights, 1000 of each, one dumbbell, a weight far past the
// most. The work stays bounded (the board's 15 s task watchdog), and the result is still the nearest load.
TEST_CASE("dumbbell_load: the worst plate set does bounded work") {
  std::vector<session::WeightPlate> plates;
  for (int32_t step = 1; step <= 32; ++step) {
    plates.push_back({.id = {}, .weight_g = step * 250, .count = session::kMaxPlateCount, .is_hidden = false,
                      .other_keys = "{}"});
  }
  session::reset_load_work();
  const auto plan = session::plan_dumbbell(1'000'000, kHandle, plates, 1);
  REQUIRE(plan);
  CHECK(plan->ideal.loaded_g <= 1'250 + 500'000 + 2 * (8'000 + 250));  // planned up to 500 kg past the handle at most
  CHECK(plan->shortages.empty());
  CHECK(session::get_load_work() < 1'500'000);
  session::reset_load_work();
  CHECK(session::find_next_load(250'000, 1, kHandle, plates, 1, 500'000) == 250'250);
  CHECK(session::find_next_load(250'000, -1, kHandle, plates, 1, 500'000) == 249'750);
  CHECK(session::get_load_work() < 1'000'000);
}

TEST_CASE("dumbbell_load: fewest plates, then the heavier, also with many weights") {
  // 3 kg a side from 2.5, 1.25, 0.5 and 0.25 kg plates: 2.5 + 0.5 (two plates), not 1.25 + 1.25 + 0.5.
  std::vector<session::WeightPlate> plates;
  for (const int32_t weight_g : {2500, 1250, 500, 250}) {
    plates.push_back({.id = {}, .weight_g = weight_g, .count = 8, .is_hidden = false, .other_keys = "{}"});
  }
  const auto plan = session::plan_dumbbell(7250, kHandle, plates, 2);
  REQUIRE(plan);
  CHECK(plan->ideal == DumbbellLoad{7250, {2500, 500}});
  // 2.5 a side as 1.25 + 1.25 or 2.5: one plate wins.
  CHECK(session::plan_dumbbell(6250, kHandle, plates, 2)->ideal == DumbbellLoad{6250, {2500}});
  // 1.5 a side: 1.25 + 0.25 (two plates, the heavier first) before 0.5 + 0.5 + 0.5.
  CHECK(session::plan_dumbbell(4250, kHandle, plates, 2)->ideal == DumbbellLoad{4250, {1250, 250}});
}
