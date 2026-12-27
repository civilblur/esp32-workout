// Copied from esp32-music-display tests/host/home_assistant/entity_filter_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_filter.h"

#include <doctest/doctest.h>

#include <array>
#include <string_view>
#include <vector>

namespace {

const std::vector<home_assistant::EntityOption> kOptions{{"scene.good_night", "Good Night", "unknown"},
                                                         {"script.party_mode", "Party Mode", "off"},
                                                         {"script.shuffle", "Shuffle", "off"}};

}  // namespace

TEST_CASE("make_filtered_options finds the search text in the name or the entity id, case ignored") {
  const auto by_name = home_assistant::make_filtered_options(kOptions, {.search_text = " SHUF "});
  REQUIRE(by_name.size() == 1);
  CHECK(by_name[0].entity_id == "script.shuffle");
  CHECK(home_assistant::make_filtered_options(kOptions, {.search_text = "party_m"}).size() == 1);
  CHECK(home_assistant::make_filtered_options(kOptions, {.search_text = "xyz"}).empty());
}

TEST_CASE("make_filtered_options keeps only the chosen domain") {
  const auto scripts = home_assistant::make_filtered_options(kOptions, {.domain = "script"});
  REQUIRE(scripts.size() == 2);
  CHECK(scripts[0].entity_id == "script.party_mode");
  CHECK(home_assistant::make_filtered_options(kOptions, {.search_text = "night", .domain = "script"}).empty());
}

TEST_CASE("make_option_domains lists the domains that have options, in the given order") {
  constexpr std::array<std::string_view, 3> kDomains{"script", "automation", "scene"};
  const auto domains = home_assistant::make_option_domains(kOptions, kDomains);
  REQUIRE(domains.size() == 2);
  CHECK(domains[0] == "script");
  CHECK(domains[1] == "scene");
}

TEST_CASE("is_lead_matching finds the search text in a lead row's label, never under a domain segment") {
  CHECK(home_assistant::is_lead_matching("none", {}));
  CHECK(home_assistant::is_lead_matching("none", {.search_text = "NON"}));
  CHECK(home_assistant::is_lead_matching("Volume", {.search_text = " vol "}));
  CHECK_FALSE(home_assistant::is_lead_matching("Volume", {.search_text = "hall"}));
  CHECK_FALSE(home_assistant::is_lead_matching("none", {.domain = "sensor"}));
}

TEST_CASE("make_filtered_options keeps playing media players for ACTIVE and all but unavailable for AVAILABLE") {
  using home_assistant::PlayerStateFilter;
  const std::vector<home_assistant::EntityOption> players{{"media_player.den", "Den", "playing"},
                                                          {"media_player.garden", "Garden", "unavailable"},
                                                          {"media_player.kitchen", "Kitchen", "paused"},
                                                          {"media_player.office", "Office", "unknown"}};
  const auto active = home_assistant::make_filtered_options(players, {.player_state = PlayerStateFilter::active});
  REQUIRE(active.size() == 1);
  CHECK(active[0].name == "Den");
  const auto available =
      home_assistant::make_filtered_options(players, {.player_state = PlayerStateFilter::available});
  REQUIRE(available.size() == 3);
  CHECK(available[1].name == "Kitchen");
  CHECK(home_assistant::make_filtered_options(players, {.search_text = "kit", .player_state = PlayerStateFilter::active})
            .empty());
  CHECK(home_assistant::make_filtered_options(players, {}).size() == 4);
  CHECK_FALSE(home_assistant::is_lead_matching("Same as media player", {.player_state = PlayerStateFilter::active}));
}
