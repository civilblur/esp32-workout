// Copied from esp32-music-display tests/host/fakes/fake_ha_discovery.h at a4cb6b61; changed: nothing
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "home_assistant/port/ha_discovery.h"

// HaDiscovery that keeps every request until the test answers it through `pending[i](...)`.
class FakeHaDiscovery final : public home_assistant::HaDiscovery {
 public:
  std::vector<std::function<void(std::optional<std::string>)>> pending;

  void fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) override {
    pending.push_back(std::move(on_done));
  }
};
