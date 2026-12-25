// get_reorder_slot and the rest of a reorder's sums: see ui_kit/reorder_plan.h.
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
    const int32_t middle = rows[i].top + rows[i].height / 2;
    if ((i < from && lifted_top >= middle) || (i > from && lifted_bottom > middle)) ++slot;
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

int32_t get_lifted_top(std::span<const ReorderRow> rows, size_t from, int32_t press_y, int32_t finger_y,
                       int32_t scrolled_px) {
  if (from >= rows.size()) return 0;
  const int32_t lowest = rows.back().top + rows.back().height - rows[from].height;
  return std::clamp(rows[from].top + finger_y - press_y + scrolled_px, rows.front().top,
                    std::max(rows.front().top, lowest));
}

std::optional<std::pair<size_t, size_t>> get_reorder_move(size_t from, size_t to, bool is_cancelled) {
  if (is_cancelled || from == to) return std::nullopt;
  return std::pair<size_t, size_t>{from, to};
}

int32_t get_auto_scroll_px(int32_t finger_y, int32_t press_y, const AutoScrollFrame& frame, uint32_t elapsed_ms) {
  // How deep in a zone the finger is, 1 at its inner end up to the zone's width at the edge and past it; only toward
  // the edge it moved to since the lift, and only while the list goes on past that edge.
  int32_t depth = 0;
  int32_t direction = 0;
  int32_t room = 0;  // how far the list's end is past the edge
  if (finger_y < press_y && finger_y < frame.view_top + kAutoScrollZonePx) {
    depth = frame.view_top + kAutoScrollZonePx - finger_y;
    direction = -1;
    room = frame.view_top - frame.list_top;
  } else if (finger_y > press_y && finger_y > frame.view_bottom - kAutoScrollZonePx) {
    depth = finger_y - (frame.view_bottom - kAutoScrollZonePx);
    direction = 1;
    room = frame.list_bottom - frame.view_bottom;
  }
  if (direction == 0 || room <= 0) return 0;
  depth = std::min(depth, kAutoScrollZonePx);
  const int64_t step_ms = std::min(elapsed_ms, kAutoScrollMaxStepMs);
  const int64_t full = int64_t{kAutoScrollMaxPxPerS} * step_ms;  // px x 1000 at the top speed
  // Rounded up, so the zone's inner end still moves; the top speed exactly at the edge.
  const int64_t whole = int64_t{kAutoScrollZonePx} * 1000;
  const int64_t px = depth == kAutoScrollZonePx ? full / 1000 : (full * depth + whole - 1) / whole;
  return direction * static_cast<int32_t>(std::min<int64_t>(px, room));
}

}  // namespace ui_kit
