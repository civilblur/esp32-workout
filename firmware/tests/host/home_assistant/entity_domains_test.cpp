#include "home_assistant/model/entity_domains.h"

#include <doctest/doctest.h>

#include <array>
#include <string_view>

TEST_CASE("kActionDomains lists only Home Assistant's own domains, in the picker's order") {
  constexpr std::array<std::string_view, 5> kExpected{"script", "scene", "automation", "button", "input_button"};
  CHECK(home_assistant::kActionDomains == kExpected);
  CHECK(home_assistant::kNotifyDomain == "notify");
}
