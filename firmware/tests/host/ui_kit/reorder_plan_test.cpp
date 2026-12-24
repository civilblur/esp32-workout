#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/reorder_plan.h"

using ui_kit::ReorderRow;

namespace {
// Three rows 60 px tall, one under the other.
constexpr std::array<ReorderRow, 3> kRows{{{0, 60}, {60, 60}, {120, 60}}};
}  // namespace

TEST_CASE("half over another row swaps them") {
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 0) == 0);
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 30) == 0);  // its bottom 90: at row 1's middle, not past it
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 31) == 1);  // 91: past it
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 91) == 2);  // 151: past row 2's middle
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 90) == 2);  // up: its top 90 at row 1's middle, not past it
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 89) == 1);
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 29) == 0);  // past row 0's middle too
}

TEST_CASE("the first and the last slot are reached with the lifted row kept within the list") {
  CHECK(ui_kit::get_reorder_slot(kRows, 0, ui_kit::get_lifted_top(kRows, 0, 30, 900)) == 2);
  CHECK(ui_kit::get_reorder_slot(kRows, 2, ui_kit::get_lifted_top(kRows, 2, 150, -900)) == 0);
  CHECK(ui_kit::get_reorder_slot(kRows, 1, 0) == 0);
}

TEST_CASE("the others slide to open the gap where the lifted row would land") {
  CHECK(ui_kit::get_reorder_shifts(kRows, 0, 0) == std::vector<int32_t>{0, 0, 0});
  CHECK(ui_kit::get_reorder_shifts(kRows, 0, 2) == std::vector<int32_t>{0, -60, -60});
  CHECK(ui_kit::get_reorder_shifts(kRows, 2, 0) == std::vector<int32_t>{60, 60, 0});
  CHECK(ui_kit::get_reorder_shifts(kRows, 1, 2) == std::vector<int32_t>{0, 0, -60});
  CHECK(ui_kit::get_reorder_slot_top(kRows, 0, 2) == 120);
  CHECK(ui_kit::get_reorder_slot_top(kRows, 2, 0) == 0);
  CHECK(ui_kit::get_reorder_slot_top(kRows, 1, 1) == 60);
}

TEST_CASE("rows of different heights: the gap is the lifted row's height") {
  const std::array<ReorderRow, 3> rows{{{0, 60}, {60, 90}, {150, 60}}};
  CHECK(ui_kit::get_reorder_shifts(rows, 2, 0) == std::vector<int32_t>{60, 60, 0});
  CHECK(ui_kit::get_reorder_slot_top(rows, 2, 0) == 0);
  CHECK(ui_kit::get_reorder_shifts(rows, 1, 2) == std::vector<int32_t>{0, 0, -90});
  CHECK(ui_kit::get_reorder_slot_top(rows, 1, 2) == 120);  // under the last row as it moves up: 150 + 60 - 90
}

TEST_CASE("the lifted row follows the finger 1:1, kept within the list") {
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 100) == 80);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 40) == 20);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, -500) == 0);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 900) == 120);
}

TEST_CASE("a drop saves the move; back in place or a cancelled drag saves nothing") {
  CHECK(ui_kit::get_reorder_move(0, 2, false) == std::optional<std::pair<size_t, size_t>>({0, 2}));
  CHECK_FALSE(ui_kit::get_reorder_move(1, 1, false));
  CHECK_FALSE(ui_kit::get_reorder_move(0, 2, true));
}
