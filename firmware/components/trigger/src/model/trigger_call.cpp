// Copied from esp32-music-display components/trigger/src/model/trigger_call.cpp at 63816ace; changed: nothing
#include "trigger/model/trigger_call.h"

#include <string>

namespace trigger {

bool is_trigger_state_shown(std::string_view entity_id) {
  return entity_id.starts_with("automation.");  // a script's Off only means "not running now"
}

shared::Result<home_assistant::ServiceCall> make_trigger_call(std::string_view entity_id) {
  const std::string_view domain = entity_id.substr(0, entity_id.find('.'));
  if (domain.size() == entity_id.size()) {
    return std::unexpected(shared::Error::unsupported);
  }
  std::string_view service;
  if (domain == "script" || domain == "scene") {
    service = "turn_on";
  } else if (domain == "automation") {
    service = "trigger";
  } else if (domain == "button" || domain == "input_button") {
    service = "press";
  } else {
    return std::unexpected(shared::Error::unsupported);
  }
  return home_assistant::ServiceCall{std::string{domain}, std::string{service}, std::string{entity_id}};
}

}  // namespace trigger
