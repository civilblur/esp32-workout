#include <doctest/doctest.h>

#include "shared/model/list_spot.h"

// Owner 2026-12-13: closing a big countdown brings the tab back where it was when the card or row was tapped.
TEST_CASE("the tapped card comes back to the same place on screen") {
  const shared::ListSpot spot{.scroll_y = 300, .item_top = 120};  // the card's top 120 px down the visible list
  CHECK(shared::to_return_scroll_y(spot, 420, 2000) == 300);       // the same list
  CHECK(shared::to_return_scroll_y(spot, 220, 2000) == 100);       // a card above it went: it follows the card
}

TEST_CASE("without the tapped card the saved scroll, clamped to the list's new height") {
  const shared::ListSpot spot{.scroll_y = 300, .item_top = 120};
  CHECK(shared::to_return_scroll_y(spot, std::nullopt, 2000) == 300);
  CHECK(shared::to_return_scroll_y(spot, std::nullopt, 180) == 180);  // shorter now
  CHECK(shared::to_return_scroll_y(spot, std::nullopt, 0) == 0);      // no longer scrolls
  CHECK(shared::to_return_scroll_y(spot, 40, 2000) == 0);             // never above the top
}
