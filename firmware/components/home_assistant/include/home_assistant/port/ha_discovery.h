// Copied from esp32-music-display components/home_assistant/include/home_assistant/port/ha_discovery.h at a4cb6b61; changed: nothing
#pragma once

#include <functional>
#include <optional>
#include <string>

namespace home_assistant {

// Finds the Home Assistant URL on the LAN (mDNS `_home-assistant._tcp`). `on_done` runs on the main loop.
class HaDiscovery {
 public:
  virtual ~HaDiscovery() = default;
  virtual void fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) = 0;  // nullopt when none found
};

}  // namespace home_assistant
