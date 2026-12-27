// Copied from esp32-music-display tests/host/home_assistant/entity_picker_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_picker.h"

#include <doctest/doctest.h>

#include <vector>

TEST_CASE("make_picker_items shows entity_id and state and marks the selected entity") {
  const std::vector<home_assistant::EntityOption> options{{"media_player.kitchen", "Kitchen", "playing"},
                                                          {"media_player.den", "Den", "off"}};
  const auto items = home_assistant::make_picker_items(options, "media_player.den");
  REQUIRE(items.size() == 2);
  CHECK(items[0].name == "Kitchen");
  CHECK(items[0].detail_text == "media_player.kitchen");
  CHECK(items[0].state_text == "Playing");
  CHECK_FALSE(items[0].is_selected);
  CHECK(items[1].is_selected);
}
