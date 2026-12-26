// Copied from esp32-music-display components/home_assistant/include/home_assistant/adapter/mdns_ha_discovery.h at a4cb6b61; changed: Scheduler given
#pragma once

// HaDiscovery over the mDNS component (device only): a 3 s `_home-assistant._tcp` query on a short task. The URL is
// the first answer's TXT `internal_url` / `base_url` (make_discovered_url), else `http://<its IPv4>:<its port>`.
// Call after Wi-Fi is up; on_done runs on the main loop.

#include <functional>
#include <optional>
#include <string>

#include "home_assistant/port/ha_discovery.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

class MdnsHaDiscovery final : public HaDiscovery {
 public:
  explicit MdnsHaDiscovery(shared::Scheduler& loop) : loop_(loop) {}  // `loop` runs on_done
  void fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) override;

 private:
  shared::Scheduler& loop_;
};

}  // namespace home_assistant
