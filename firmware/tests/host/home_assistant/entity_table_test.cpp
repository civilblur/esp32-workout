// Copied from esp32-music-display tests/host/home_assistant/entity_table_test.cpp at a4cb6b61; changed: nothing
#include "home_assistant/model/entity_table.h"

#include <doctest/doctest.h>

#include <string_view>
#include <vector>

#include "shared/model/json.h"

namespace {

// Parses event_json (as the WebSocket message's event member) and folds it into table. The changed ids view the
// parsed event, gone on return: callers check only has_value.
shared::Result<std::vector<std::string_view>> apply_event_text(home_assistant::EntityTable& table,
                                                               std::string_view event_json) {
  const shared::Result<shared::Json> event = shared::parse_json(event_json);
  REQUIRE(event.has_value());
  return home_assistant::apply_entities_event(table, **event);
}

}  // namespace

TEST_CASE("apply_entities_event adds, changes, removes attributes and entities") {
  home_assistant::EntityTable t;
  CHECK(apply_event_text(
            t, R"({"a":{"media_player.k":{"s":"playing","a":{"media_title":"One","volume_level":0.5,"is_volume_muted":false}}}})")
            .has_value());
  CHECK(t["media_player.k"].state == "playing");
  CHECK(t["media_player.k"].attributes["media_title"] == "One");
  CHECK(t["media_player.k"].attributes["volume_level"] == "0.5");
  CHECK(apply_event_text(
            t, R"({"c":{"media_player.k":{"+":{"s":"paused","a":{"media_title":"Two"}},"-":{"a":["volume_level"]}}}})")
            .has_value());
  CHECK(t["media_player.k"].state == "paused");
  CHECK(t["media_player.k"].attributes["media_title"] == "Two");
  CHECK_FALSE(t["media_player.k"].attributes.contains("volume_level"));
  CHECK(apply_event_text(t, R"({"r":["media_player.k"]})").has_value());
  CHECK(t.empty());
}

TEST_CASE("apply_entities_event writes numbers and booleans as text and keeps the entity id") {
  home_assistant::EntityTable t;
  REQUIRE(apply_event_text(t, R"({"a":{"media_player.k":{"s":"on","a":{"media_duration":215,"is_volume_muted":false}}}})")
              .has_value());
  CHECK(t["media_player.k"].entity_id == "media_player.k");
  CHECK(t["media_player.k"].attributes["media_duration"] == "215");
  CHECK(t["media_player.k"].attributes["is_volume_muted"] == "false");
}

TEST_CASE("apply_entities_event replaces an entity sent again in full and leaves the others") {
  home_assistant::EntityTable t;
  REQUIRE(apply_event_text(t, R"({"a":{"media_player.k":{"s":"on","a":{"media_title":"One"}},"light.x":{"s":"on"}}})")
              .has_value());
  REQUIRE(apply_event_text(t, R"({"a":{"media_player.k":{"s":"off","a":{}}}})").has_value());
  CHECK(t["media_player.k"].state == "off");
  CHECK(t["media_player.k"].attributes.empty());
  CHECK(t["light.x"].state == "on");
}

TEST_CASE("apply_entities_event rejects an event that is not an object, leaving the table") {
  home_assistant::EntityTable t;
  REQUIRE(apply_event_text(t, R"({"a":{"light.x":{"s":"on"}}})").has_value());
  CHECK(apply_event_text(t, "[]").error() == shared::Error::protocol_invalid);
  CHECK(t.size() == 1);
}

TEST_CASE("apply_entities_event names the added and really changed entities once, not the unchanged ones") {
  home_assistant::EntityTable t;
  const shared::Result<shared::Json> added =
      shared::parse_json(R"({"a":{"light.x":{"s":"on"},"media_player.k":{"s":"idle"}}})");
  REQUIRE(added.has_value());
  CHECK(home_assistant::apply_entities_event(t, **added) == std::vector<std::string_view>{"light.x", "media_player.k"});
  const shared::Result<shared::Json> changed = shared::parse_json(
      R"({"a":{"light.x":{"s":"on"}},"c":{"media_player.k":{"+":{"s":"paused","lu":1.5}},"light.x":{"+":{"lu":2.5},"-":{"a":["none"]}}},"r":["fan.y"]})");
  REQUIRE(changed.has_value());
  CHECK(home_assistant::apply_entities_event(t, **changed) == std::vector<std::string_view>{"media_player.k"});
}
