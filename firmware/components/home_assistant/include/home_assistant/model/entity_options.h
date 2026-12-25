// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/entity_options.h at a4cb6b61; changed: nothing
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "shared/model/error.h"

namespace home_assistant {

// An entity offered in a picker.
struct EntityOption {
  std::string entity_id;
  std::string name;
  std::string state;
  std::string device_class{};  // attribute device_class; "" = none
  std::string unit{};          // attribute unit_of_measurement; "" = none
};

// Home Assistant's `/api/states` reply → the entities in `domains` as options sorted by name (case ignored for ASCII
// letters), name = `friendly_name` (else the entity id). Reads one state at a time, so a large reply needs no more
// memory than its biggest state. protocol_invalid when malformed. (`/api/states` works for every user;
// `/api/template` only for admins.)
shared::Result<std::vector<EntityOption>> parse_entity_options(std::string_view states_json,
                                                               std::span<const std::string_view> domains);

}  // namespace home_assistant
