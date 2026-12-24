#pragma once
// Where a tab's list was when a card or a row opened the big countdown, to bring it back there when the big countdown
// closes (owner 2026-12-13: going back and forth lost the place). Kept in RAM only.
#include <algorithm>
#include <cstdint>
#include <optional>

namespace shared {

struct ListSpot {
  int32_t scroll_y = 0;  // the list's scroll
  int32_t item_top = 0;  // the tapped card's or row's top, from the top of the list's visible area
};

// The scroll that brings the list back: the tapped card or row at the same place on screen when it is still there
// (item_top_in_content: its top in the rebuilt list, unscrolled), else the saved scroll; clamped to 0..max_scroll_y
// (the list may be shorter now).
inline int32_t to_return_scroll_y(const ListSpot& spot, std::optional<int32_t> item_top_in_content,
                                  int32_t max_scroll_y) {
  const int32_t wanted = item_top_in_content ? *item_top_in_content - spot.item_top : spot.scroll_y;
  return std::clamp<int32_t>(wanted, 0, std::max<int32_t>(max_scroll_y, 0));
}

}  // namespace shared
