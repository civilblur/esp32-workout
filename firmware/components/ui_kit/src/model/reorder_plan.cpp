#include "ui_kit/reorder_plan.h"

#include <algorithm>

namespace ui_kit {

size_t get_reorder_slot(std::span<const ReorderRow> rows, size_t from, int32_t lifted_top) {
  if (from >= rows.size()) return 0;
  const int32_t lifted_bottom = lifted_top + rows[from].height;
  size_t slot = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    // Half over another row swaps them: a row above stays above until the lifted top passes its middle, a row below
    // goes above once the lifted bottom passes its middle (so the ends are reached within the list).
    const int32_t other = rows[i].top + rows[i].height / 2;
    if ((i < from && lifted_top >= other) || (i > from && lifted_bottom > other)) ++slot;
  }
  return slot;
}

std::vector<int32_t> get_reorder_shifts(std::span<const ReorderRow> rows, size_t from, size_t to) {
  std::vector<int32_t> shifts(rows.size(), 0);
  if (from >= rows.size() || to >= rows.size()) return shifts;
  const int32_t gap = rows[from].height;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (from < to && i > from && i <= to) shifts[i] = -gap;
    if (to < from && i >= to && i < from) shifts[i] = gap;
  }
  return shifts;
}

int32_t get_reorder_slot_top(std::span<const ReorderRow> rows, size_t from, size_t to) {
  if (from >= rows.size() || to >= rows.size()) return 0;
  if (to > from) return rows[to].top + rows[to].height - rows[from].height;
  return rows[to].top;
}

int32_t get_lifted_top(std::span<const ReorderRow> rows, size_t from, int32_t press_y, int32_t finger_y) {
  if (from >= rows.size()) return 0;
  const int32_t lowest = rows.back().top + rows.back().height - rows[from].height;
  return std::clamp(rows[from].top + finger_y - press_y, rows.front().top, std::max(rows.front().top, lowest));
}

std::optional<std::pair<size_t, size_t>> get_reorder_move(size_t from, size_t to, bool is_cancelled) {
  if (is_cancelled || from == to) return std::nullopt;
  return std::pair<size_t, size_t>{from, to};
}

}  // namespace ui_kit
