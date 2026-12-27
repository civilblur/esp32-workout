#include "home_assistant/model/entity_label.h"

#include <doctest/doctest.h>

TEST_CASE("make_custom_label drops the outer spaces; a label of spaces only is the default") {
  CHECK(home_assistant::make_custom_label("  Gym lamp  ") == "Gym lamp");
  CHECK(home_assistant::make_custom_label("   ").empty());
}

TEST_CASE("to_shown_label shows the custom label, else the default") {
  CHECK(home_assistant::to_shown_label("Gym lamp", "Ceiling") == "Gym lamp");
  CHECK(home_assistant::to_shown_label("", "Ceiling") == "Ceiling");
}
