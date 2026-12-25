#pragma once
// A reorderable list's drag as pure numbers (GLOSSARY "Drag handle"; started from esp32-commute-simple's
// ui_kit/reorder_plan.h): the slot the lifted row would land in, how far each other row slides to open that gap, where
// the lifted row settles, what the drop saves, and how fast the page scrolls by itself while the finger is near its top
// or bottom edge. make_reorderable (ui_kit/widgets.h) moves only the rows' translate_y and the page's scroll by these,
// so a frame of the drag is light; the host tests check the sums.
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

// The lifted row's top as the finger moves 1:1 from press_y to finger_y (screen y) while the page scrolled
// scrolled_px further down since the lift (the auto-scroll: the list moved up under the finger by that much), kept
// within the list's rows.
int32_t get_lifted_top(std::span<const ReorderRow> rows, size_t from, int32_t press_y, int32_t finger_y,
                       int32_t scrolled_px);

// What a drag ends in: the move to save (from, to), or nothing when the row is back where it was or the drag was
// cancelled (the finger lost, the page left): then it slides back and nothing is saved.
std::optional<std::pair<size_t, size_t>> get_reorder_move(size_t from, size_t to, bool is_cancelled);

// A list of fewer than two rows can't be reordered: it gets no drag handle.
constexpr bool is_reorderable(size_t row_count) { return row_count >= 2; }

// One drag at a time per list. The groups of one list (each variant's rows under its header) share one guard: a lift
// in one group while another group's row is lifted or settling would move rows under it. try_start takes it for a
// group (false when any group holds it, that one included); end frees it, only for the group that holds it.
class ReorderGuard {
 public:
  bool try_start(const void* group) {
    if (owner_ != nullptr) return false;
    owner_ = group;
    return true;
  }
  void end(const void* group) {
    if (owner_ == group) owner_ = nullptr;
  }
  bool is_busy() const { return owner_ != nullptr; }

 private:
  const void* owner_ = nullptr;
};

// The auto-scroll: within kAutoScrollZonePx of the page's visible top or bottom (one row), the page scrolls toward that
// edge, from 0 at the zone's inner end up to kAutoScrollMaxPxPerS at the edge and past it. Only toward the edge the
// finger has moved to since the lift, so a row lifted near an edge stays put until it is dragged that way.
inline constexpr int32_t kAutoScrollZonePx = 56;
inline constexpr int32_t kAutoScrollMaxPxPerS = 600;
inline constexpr uint32_t kAutoScrollMaxStepMs = 50;  // a longer gap between two reads scrolls no further

// Where things are on the screen (y): the page's visible part (both rows inside it) and the lifted row's list.
struct AutoScrollFrame {
  int32_t view_top = 0;
  int32_t view_bottom = 0;
  int32_t list_top = 0;
  int32_t list_bottom = 0;  // its last row, inside it
};

// How far the page scrolls now, elapsed_ms after the last step: positive further down the page (the content moves
// up), negative up, 0 none. finger_y and press_y on the screen. It never scrolls the list's end past the page's edge:
// the lifted row stops at its list's end, so there is nothing more to show it.
int32_t get_auto_scroll_px(int32_t finger_y, int32_t press_y, const AutoScrollFrame& frame, uint32_t elapsed_ms);

}  // namespace ui_kit
