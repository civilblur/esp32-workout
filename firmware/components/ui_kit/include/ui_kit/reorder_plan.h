#pragma once
// A reorderable list's drag as pure numbers (owner bug report 2026-12-13: reordering as iOS does it, not "visually
// binary"): the slot the lifted row would land in, how far each other row slides to open that gap, where the lifted row
// settles, and what the drop saves. make_reorderable (ui_kit/widgets.h) moves only the rows' translate_y by these, so a
// frame of the drag is light; the host tests check the sums.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ui_kit {

// A row as laid out when the drag began: its top and height in the list, the rows one under the other.
struct ReorderRow {
  int32_t top = 0;
  int32_t height = 0;
};

// The slot row `from` lands in with its top at lifted_top: how many of the other rows are above it. Half over another
// row swaps them: a row above stays above until the lifted top passes its middle, a row below goes above once the
// lifted bottom passes its middle.
size_t get_reorder_slot(std::span<const ReorderRow> rows, size_t from, int32_t lifted_top);

// Each row's slide (translate_y) while row `from` would land in slot `to`: the rows between move by its height to open
// the gap; the others, and `from` itself, 0.
std::vector<int32_t> get_reorder_shifts(std::span<const ReorderRow> rows, size_t from, size_t to);

// The top row `from` settles at in slot `to`.
int32_t get_reorder_slot_top(std::span<const ReorderRow> rows, size_t from, size_t to);

// The lifted row's top as the finger moves 1:1 from press_y to finger_y, kept within the list's rows.
int32_t get_lifted_top(std::span<const ReorderRow> rows, size_t from, int32_t press_y, int32_t finger_y);

// What a drag ends in: the move to save (from, to), or nothing when the row is back where it was or the drag was
// cancelled (the finger lost or lifted outside the list): then it slides back and nothing is saved.
std::optional<std::pair<size_t, size_t>> get_reorder_move(size_t from, size_t to, bool is_cancelled);

}  // namespace ui_kit
