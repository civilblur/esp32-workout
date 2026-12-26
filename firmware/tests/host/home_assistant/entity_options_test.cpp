// Copied from esp32-music-display tests/host/home_assistant/entity_options_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_options.h"

#include <doctest/doctest.h>

#include <array>
#include <string_view>

namespace {
constexpr std::array<std::string_view, 1> kMediaPlayers{"media_player"};
}

TEST_CASE("parse_entity_options keeps the asked domains from /api/states, sorted by friendly name") {
  auto list = home_assistant::parse_entity_options(
                  R"([{"entity_id":"media_player.b","state":"off","attributes":{"friendly_name":"Kid\u2019s room"}},)"
                  R"( {"entity_id":"light.hall","state":"on","attributes":{"note":"media_player.x ]},"}},)"
                  "\n"
                  R"( {"entity_id":"media_player.a","state":"playing","attributes":{"friendly_name":"Kitchen"}},)"
                  R"( {"entity_id":"media_player.c","state":"idle","attributes":{}}])",
                  kMediaPlayers)
                  .value();
  REQUIRE(list.size() == 3);
  CHECK(list[0].name == "Kid’s room");
  CHECK(list[1].entity_id == "media_player.a");
  CHECK(list[1].state == "playing");
  CHECK(list[2].name == "media_player.c");
  CHECK(home_assistant::parse_entity_options("[]", kMediaPlayers).value().empty());
  CHECK(home_assistant::parse_entity_options("nope", kMediaPlayers).error() == shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_entity_options(R"([{"entity_id":"media_player.a")", kMediaPlayers).error() ==
        shared::Error::protocol_invalid);
}

TEST_CASE("parse_entity_options turns down a stray close brace instead of looping on it") {
  CHECK(home_assistant::parse_entity_options(R"([{"entity_id":"media_player.a"}}])", kMediaPlayers).error() ==
        shared::Error::protocol_invalid);
  CHECK(home_assistant::parse_entity_options("[}]", kMediaPlayers).error() == shared::Error::protocol_invalid);
}

TEST_CASE("parse_entity_options sorts names without regard to case") {
  constexpr std::array<std::string_view, 2> kDomains{"script", "scene"};
  auto list = home_assistant::parse_entity_options(
                  R"([{"entity_id":"script.b","state":"off","attributes":{"friendly_name":"bedtime"}},)"
                  R"({"entity_id":"scene.a","state":"off","attributes":{"friendly_name":"Alarm"}}])",
                  kDomains)
                  .value();
  REQUIRE(list.size() == 2);
  CHECK(list[0].name == "Alarm");
  CHECK(list[1].name == "bedtime");
}
