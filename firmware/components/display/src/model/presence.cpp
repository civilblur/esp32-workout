// Copied from esp32-music-display components/screen_schedule/src/model/presence.cpp at 63816ace; changed: namespace
// display.
#include "display/model/presence.h"

#include <algorithm>

#include "home_assistant/model/entity_domains.h"
#include "home_assistant/model/entity_filter.h"

namespace display {
namespace {

template <std::size_t Count>
bool is_listed(const std::array<std::string_view, Count>& list, std::string_view text) {
  return std::ranges::find(list, text) != list.end();
}

}  // namespace

bool is_presence_sensor(const home_assistant::EntityOption& option) {
  return is_listed(home_assistant::kPresenceDomains, home_assistant::get_entity_domain(option.entity_id)) &&
         is_listed(kPresenceDeviceClasses, option.device_class);
}

Presence to_presence(std::string_view state) {
  if (state == "on") return Presence::occupied;
  if (state == "off") return Presence::vacant;
  return Presence::unknown;
}

std::string_view to_presence_text(Presence presence) {
  switch (presence) {
    case Presence::occupied:
      return "occupied";
    case Presence::vacant:
      return "vacant";
    case Presence::unknown:
      break;
  }
  return "unknown";
}

int64_t to_timeout_idle_ms(Presence presence, int64_t presence_ms, int64_t touch_idle_ms) {
  if (presence == Presence::occupied) return 0;
  return std::min(presence_ms, touch_idle_ms);
}

}  // namespace display
