// EntityPickerSource (home_assistant/service/entity_picker_source.h): an entity picker's options from /api/states or,
// for the notify services, /api/services, through HaConnection::fetch_resource (FakeHaConnection answers).
#include "home_assistant/service/entity_picker_source.h"

#include <doctest/doctest.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fakes/fake_ha_connection.h"
#include "home_assistant/model/entity_domains.h"
#include "home_assistant/model/entity_filter.h"

using home_assistant::EntityOption;
using home_assistant::EntityPickerSource;
using home_assistant::PickerSpec;
using shared::Error;

namespace {

// The presence picker's rule (plan 6b's display::is_presence_sensor): occupancy, presence and motion binary sensors.
bool is_presence_sensor(const EntityOption& option) {
  return home_assistant::get_entity_domain(option.entity_id) == "binary_sensor" &&
         (option.device_class == "occupancy" || option.device_class == "presence" || option.device_class == "motion");
}

// A light, a motion sensor and a door sensor.
constexpr std::string_view kStates =
    R"([{"entity_id":"light.hallway","state":"on","attributes":{"friendly_name":"Hallway"}},)"
    R"({"entity_id":"binary_sensor.hallway_motion","state":"off",)"
    R"("attributes":{"friendly_name":"Hallway motion","device_class":"motion"}},)"
    R"({"entity_id":"binary_sensor.front_door","state":"off",)"
    R"("attributes":{"friendly_name":"Front door","device_class":"door"}}])";

constexpr std::string_view kServices =
    R"([{"domain":"light","services":{"turn_on":{"name":"Turn on"},"turn_off":{"name":"Turn off"}}},)"
    R"({"domain":"notify","services":{"mobile_app_phone":{"name":"Send a notification via mobile_app_phone"},)"
    R"("persistent_notification":{"name":"Send a persistent notification"}}}])";

constexpr std::array<std::string_view, 1> kNotify{home_assistant::kNotifyDomain};

std::vector<uint8_t> to_body(std::string_view text) { return {text.begin(), text.end()}; }

struct Fetched {
  std::optional<shared::Result<std::vector<EntityOption>>> result;
};

}  // namespace

TEST_CASE("entity_picker_source lists the presence sensors from /api/states under the 2 MB cap") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Presence sensor", .domains = home_assistant::kPresenceDomains, .keep = is_presence_sensor},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  REQUIRE(connection.resources.size() == 1);
  CHECK(connection.resources[0].path == "/api/states");
  CHECK(connection.resources[0].max_bytes == 2 * 1024 * 1024);
  CHECK(!fetched.result.has_value());

  connection.resources[0].on_done(to_body(kStates));
  REQUIRE(fetched.result.has_value());
  REQUIRE(fetched.result->has_value());
  const std::vector<EntityOption>& options = **fetched.result;
  REQUIRE(options.size() == 1);
  CHECK(options[0].entity_id == "binary_sensor.hallway_motion");
  CHECK(options[0].name == "Hallway motion");
  CHECK(options[0].state == "off");
}

TEST_CASE("entity_picker_source without keep lists every entity of the domains, sorted by name") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Presence sensor", .domains = home_assistant::kPresenceDomains},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  connection.resources[0].on_done(to_body(kStates));
  REQUIRE(fetched.result->has_value());
  REQUIRE((*fetched.result)->size() == 2);
  CHECK((**fetched.result)[0].name == "Front door");
  CHECK((**fetched.result)[1].name == "Hallway motion");
}

TEST_CASE("entity_picker_source passes too_large on: nothing is kept") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Runs", .domains = home_assistant::kActionDomains},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  connection.resources[0].on_done(std::unexpected(Error::too_large));
  REQUIRE(fetched.result.has_value());
  REQUIRE(!fetched.result->has_value());
  CHECK(fetched.result->error() == Error::too_large);
}

TEST_CASE("entity_picker_source turns a reply that is not the list into protocol_invalid") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Runs", .domains = home_assistant::kActionDomains},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  connection.resources[0].on_done(to_body("<html>proxy</html>"));
  REQUIRE(!fetched.result->has_value());
  CHECK(fetched.result->error() == Error::protocol_invalid);
}

TEST_CASE("entity_picker_source lists the notify services from /api/services") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Notify", .domains = kNotify},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  REQUIRE(connection.resources.size() == 1);
  CHECK(connection.resources[0].path == "/api/services");
  CHECK(connection.resources[0].max_bytes == 2 * 1024 * 1024);

  connection.resources[0].on_done(to_body(kServices));
  REQUIRE(fetched.result->has_value());
  const std::vector<EntityOption>& options = **fetched.result;
  REQUIRE(options.size() == 2);
  CHECK(options[0].entity_id == "notify.mobile_app_phone");
  CHECK(options[0].name == "mobile_app_phone");
  CHECK(options[1].entity_id == "notify.persistent_notification");
}

TEST_CASE("entity_picker_source applies keep to the notify services too") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Notify",
                .domains = kNotify,
                .keep = [](const EntityOption& option) { return option.entity_id == "notify.mobile_app_phone"; }},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  connection.resources[0].on_done(to_body(kServices));
  REQUIRE(fetched.result->has_value());
  REQUIRE((*fetched.result)->size() == 1);
  CHECK((**fetched.result)[0].entity_id == "notify.mobile_app_phone");
}

TEST_CASE("entity_picker_source without notify in /api/services lists nothing") {
  FakeHaConnection connection;
  EntityPickerSource source(connection);
  Fetched fetched;
  source.fetch({.title = "Notify", .domains = kNotify},
               [&fetched](shared::Result<std::vector<EntityOption>> result) { fetched.result = std::move(result); });
  connection.resources[0].on_done(to_body(R"([{"domain":"light","services":{"turn_on":{}}}])"));
  REQUIRE(fetched.result->has_value());
  CHECK((*fetched.result)->empty());
}
