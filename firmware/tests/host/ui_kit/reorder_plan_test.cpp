// A reorderable list's drag as numbers (ui_kit/reorder_plan.h): the slot, the others' slides, the drop, the cancel and
// the auto-scroll near the page's edges.
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "ui_kit/reorder_plan.h"

using ui_kit::ReorderRow;

namespace {

// Three rows 56 px tall, one under the other.
constexpr std::array<ReorderRow, 3> kRows{{{0, 56}, {56, 56}, {112, 56}}};
// The page's visible part on the screen: under the 88 px of status bar and header.
constexpr int32_t kViewTop = 88;
constexpr int32_t kViewBottom = 479;
// A list far longer than the page, so neither of its ends stops the auto-scroll.
constexpr ui_kit::AutoScrollFrame kFrame{.view_top = kViewTop, .view_bottom = kViewBottom, .list_top = -1000,
                                         .list_bottom = 2000};

ui_kit::AutoScrollFrame make_view(int32_t top, int32_t bottom) {
  return {.view_top = top, .view_bottom = bottom, .list_top = -1000, .list_bottom = 2000};
}

}  // namespace

TEST_CASE("reorder_plan: half over another row swaps them") {
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 0) == 0);
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 28) == 0);  // its bottom 84: at row 1's middle, not past it
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 29) == 1);  // 85: past it
  CHECK(ui_kit::get_reorder_slot(kRows, 0, 85) == 2);  // 141: past row 2's middle
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 84) == 2);  // up: its top 84 at row 1's middle, not past it
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 83) == 1);
  CHECK(ui_kit::get_reorder_slot(kRows, 2, 27) == 0);  // past row 0's middle too
}

TEST_CASE("reorder_plan: the first and the last slot are reached with the lifted row kept within the list") {
  CHECK(ui_kit::get_reorder_slot(kRows, 0, ui_kit::get_lifted_top(kRows, 0, 30, 900, 0)) == 2);
  CHECK(ui_kit::get_reorder_slot(kRows, 2, ui_kit::get_lifted_top(kRows, 2, 150, -900, 0)) == 0);
  CHECK(ui_kit::get_reorder_slot(kRows, 1, 0) == 0);
}

TEST_CASE("reorder_plan: the others slide to open the gap where the lifted row would land") {
  CHECK(ui_kit::get_reorder_shifts(kRows, 0, 0) == std::vector<int32_t>{0, 0, 0});
  CHECK(ui_kit::get_reorder_shifts(kRows, 0, 2) == std::vector<int32_t>{0, -56, -56});
  CHECK(ui_kit::get_reorder_shifts(kRows, 2, 0) == std::vector<int32_t>{56, 56, 0});
  CHECK(ui_kit::get_reorder_shifts(kRows, 1, 2) == std::vector<int32_t>{0, 0, -56});
  CHECK(ui_kit::get_reorder_slot_top(kRows, 0, 2) == 112);
  CHECK(ui_kit::get_reorder_slot_top(kRows, 2, 0) == 0);
  CHECK(ui_kit::get_reorder_slot_top(kRows, 1, 1) == 56);
}

TEST_CASE("reorder_plan: rows of different heights: the gap is the lifted row's height") {
  const std::array<ReorderRow, 3> rows{{{0, 56}, {56, 72}, {128, 56}}};
  CHECK(ui_kit::get_reorder_shifts(rows, 2, 0) == std::vector<int32_t>{56, 56, 0});
  CHECK(ui_kit::get_reorder_slot_top(rows, 2, 0) == 0);
  CHECK(ui_kit::get_reorder_shifts(rows, 1, 2) == std::vector<int32_t>{0, 0, -72});
  CHECK(ui_kit::get_reorder_slot_top(rows, 1, 2) == 112);  // under the last row as it moves up: 128 + 56 - 72
}

TEST_CASE("reorder_plan: the lifted row follows the finger 1:1, kept within the list") {
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 100, 0) == 76);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 40, 0) == 16);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, -500, 0) == 0);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 900, 0) == 112);
}

TEST_CASE("reorder_plan: a page scrolled under a still finger carries the lifted row along the list") {
  // The page scrolled 30 px further down since the lift: the finger is 30 px lower in the list.
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 80, 30) == 86);
  CHECK(ui_kit::get_lifted_top(kRows, 1, 80, 80, -40) == 16);
  CHECK(ui_kit::get_reorder_slot(kRows, 0, ui_kit::get_lifted_top(kRows, 0, 100, 100, 200)) == 2);
}

TEST_CASE("reorder_plan: a drop saves the move; back in place or a cancelled drag saves nothing") {
  CHECK(ui_kit::get_reorder_move(0, 2, false) == std::optional<std::pair<size_t, size_t>>({0, 2}));
  CHECK_FALSE(ui_kit::get_reorder_move(1, 1, false));
  CHECK_FALSE(ui_kit::get_reorder_move(0, 2, true));
}

TEST_CASE("reorder_plan: a row out of range plans nothing") {
  CHECK(ui_kit::get_reorder_slot(kRows, 3, 50) == 0);
  CHECK(ui_kit::get_reorder_shifts(kRows, 3, 0) == std::vector<int32_t>{0, 0, 0});
  CHECK(ui_kit::get_lifted_top({}, 0, 0, 50, 0) == 0);
}

TEST_CASE("reorder_plan: no auto-scroll away from the edges") {
  CHECK(ui_kit::get_auto_scroll_px(300, 200, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(kViewTop + ui_kit::kAutoScrollZonePx, 300, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom - ui_kit::kAutoScrollZonePx, 200, kFrame, 33) == 0);
}

TEST_CASE("reorder_plan: near the bottom edge the page scrolls down, faster the nearer") {
  const int32_t near = ui_kit::get_auto_scroll_px(kViewBottom - 40, 200, kFrame, 33);
  const int32_t nearer = ui_kit::get_auto_scroll_px(kViewBottom - 10, 200, kFrame, 33);
  CHECK(near > 0);
  CHECK(nearer > near);
  // At the edge and past it (the finger off the page): the top speed, kAutoScrollMaxPxPerS.
  const int32_t top_speed = ui_kit::kAutoScrollMaxPxPerS * 33 / 1000;
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, kFrame, 33) == top_speed);
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom + 30, 200, kFrame, 33) == top_speed);
  // Just inside the zone it still moves.
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom - ui_kit::kAutoScrollZonePx + 1, 200, kFrame, 33) >= 1);
}

TEST_CASE("reorder_plan: near the top edge the page scrolls up") {
  CHECK(ui_kit::get_auto_scroll_px(kViewTop + 10, 300, kFrame, 33) < 0);
  CHECK(ui_kit::get_auto_scroll_px(kViewTop - 50, 300, kFrame, 33) ==
        -ui_kit::kAutoScrollMaxPxPerS * 33 / 1000);
}

TEST_CASE("reorder_plan: a row lifted in an edge's zone scrolls only once the finger heads for that edge") {
  // Lifted at y 100, inside the top zone: still there, no scroll; moved down, none; moved up, it scrolls.
  CHECK(ui_kit::get_auto_scroll_px(100, 100, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(110, 100, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(95, 100, kFrame, 33) < 0);
  // The same at the bottom.
  CHECK(ui_kit::get_auto_scroll_px(450, 450, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(440, 450, kFrame, 33) == 0);
  CHECK(ui_kit::get_auto_scroll_px(455, 450, kFrame, 33) > 0);
}

TEST_CASE("reorder_plan: a long gap between reads scrolls no more than one step's worth") {
  const int32_t step = ui_kit::get_auto_scroll_px(kViewBottom, 200, kFrame, ui_kit::kAutoScrollMaxStepMs);
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, kFrame, 2000) == step);
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, kFrame, 0) == 0);
}

TEST_CASE("reorder_plan: where the zones overlap, the page scrolls toward the edge the finger heads for") {
  // 60 px tall: the finger is in both zones; heading up it scrolls up, heading down it scrolls down.
  CHECK(ui_kit::get_auto_scroll_px(110, 200, make_view(100, 159), 33) < 0);
  CHECK(ui_kit::get_auto_scroll_px(149, 100, make_view(100, 159), 33) > 0);
}

TEST_CASE("reorder_plan: the page scrolls no further than shows the lifted row's list's end") {
  // The list ends 5 px under the page's bottom: a full step down scrolls those 5 px, then none.
  ui_kit::AutoScrollFrame frame = kFrame;
  frame.list_bottom = kViewBottom + 5;
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, frame, 33) == 5);
  frame.list_bottom = kViewBottom;
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, frame, 33) == 0);
  frame.list_bottom = kViewBottom - 100;  // the list's end is well inside the page
  CHECK(ui_kit::get_auto_scroll_px(kViewBottom, 200, frame, 33) == 0);
  // The same at the top.
  frame = kFrame;
  frame.list_top = kViewTop - 3;
  CHECK(ui_kit::get_auto_scroll_px(kViewTop, 300, frame, 33) == -3);
  frame.list_top = kViewTop + 40;
  CHECK(ui_kit::get_auto_scroll_px(kViewTop, 300, frame, 33) == 0);
}

TEST_CASE("reorder_plan: a list of one row has nowhere to go") {
  constexpr std::array<ReorderRow, 1> one{{{0, 56}}};
  CHECK_FALSE(ui_kit::is_reorderable(one.size()));
  CHECK(ui_kit::is_reorderable(kRows.size()));
  CHECK(ui_kit::get_reorder_slot(one, 0, ui_kit::get_lifted_top(one, 0, 20, 400, 0)) == 0);
  CHECK(ui_kit::get_reorder_shifts(one, 0, 0) == std::vector<int32_t>{0});
  CHECK_FALSE(ui_kit::get_reorder_move(0, 0, false));
}

TEST_CASE("reorder_plan: one drag at a time in a list, whichever of its groups holds it") {
  ui_kit::ReorderGuard guard;
  const int b1 = 0;
  const int b2 = 0;
  CHECK(guard.try_start(&b1));
  CHECK(guard.is_busy());
  CHECK_FALSE(guard.try_start(&b2));  // B2 lifts while B1 is lifted or settling: refused
  CHECK_FALSE(guard.try_start(&b1));  // and B1 can't lift a second row either
  guard.end(&b2);                     // only the holder ends it
  CHECK(guard.is_busy());
  guard.end(&b1);
  CHECK_FALSE(guard.is_busy());
  CHECK(guard.try_start(&b2));
}
