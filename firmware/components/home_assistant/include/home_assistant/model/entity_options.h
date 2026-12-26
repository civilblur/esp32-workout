// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_options.h at a4cb6b61; changed: strings on the default std::pmr resource (PSRAM on the device); parse_notify_options added
#pragma once

#include <memory_resource>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/error.h"

namespace home_assistant {

// An entity offered in a picker. std::pmr strings: a picker holds hundreds of them, so on the device they live in
// PSRAM (the default std::pmr resource, app_main), not in the chip's scarce RAM.
struct EntityOption {
  std::pmr::string entity_id;
  std::pmr::string name;
  std::pmr::string state;
  std::pmr::string device_class{};  // attribute device_class; "" = none
  std::pmr::string unit{};          // attribute unit_of_measurement; "" = none
};

// Home Assistant's `/api/states` reply → the entities in `domains` as options sorted by name (case ignored for ASCII
// letters), name = `friendly_name` (else the entity id). Reads one state at a time, so a large reply needs no more
// memory than its biggest state. protocol_invalid when malformed. (`/api/states` works for every user;
// `/api/template` only for admins.)
shared::Result<std::vector<EntityOption>> parse_entity_options(std::string_view states_json,
                                                               std::span<const std::string_view> domains);

// Home Assistant's `/api/services` reply → the notify services as options sorted as above: entity id
// "notify.<service>", name the service's id, no state. Reads one domain at a time and parses only notify's, so a large
// reply needs no more memory than that domain. Empty without a notify domain; protocol_invalid when malformed.
shared::Result<std::vector<EntityOption>> parse_notify_options(std::string_view services_json);

}  // namespace home_assistant
