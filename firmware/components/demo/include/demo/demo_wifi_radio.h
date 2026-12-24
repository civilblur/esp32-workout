#pragma once
// A made-up Wi-Fi radio behind network::WifiRadio, for the simulator and host tests. It sees three networks: "Hemma"
// (3 bars, locked, password demo1234), "Grannen" (1 bar, open) and "Kontoret" (a login network the device cannot
// join), then whatever add_network added. Answers go through scheduler.post_job, like the hardware's.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "network/port/wifi_radio.h"
#include "shared/port/scheduler.h"

namespace demo {

inline constexpr std::string_view kDemoWifiPassword = "demo1234";

class DemoWifiRadio final : public network::WifiRadio {
 public:
  explicit DemoWifiRadio(shared::Scheduler& scheduler);

  void start_scan() override;
  void start_join(const network::WifiCredentials& credentials) override;
  void stop_join() override;
  void stop_radio() override;
  void start_radio() override;
  void set_hostname(std::string_view hostname) override { hostname_ = std::string{hostname}; }

  // The router off (or out of range): joins fail, and a link that is up drops (WifiDisconnected) at once.
  void set_router_down(bool is_down);

  // A network more than the three, heard by every scan after it (the simulator's long and non-Latin names). A locked
  // one joins with kDemoWifiPassword and refuses another password; an open one joins.
  void add_network(network::AccessPoint network) { extra_networks_.push_back(std::move(network)); }

  bool is_powered() const { return is_powered_; }
  const std::string& get_hostname() const { return hostname_; }
  int32_t get_scan_count() const { return scan_count_; }  // start_scan calls
  int32_t get_join_count() const { return join_count_; }  // start_join calls

 private:
  void answer_later(std::function<void()> answer, bool is_join);

  shared::Scheduler& scheduler_;
  int32_t scan_count_ = 0;
  int32_t join_count_ = 0;
  bool is_powered_ = true;
  bool is_router_down_ = false;
  bool is_connected_ = false;
  uint32_t join_generation_ = 0;   // bumped when the link is left or a join replaced: join answers on their way drop
  uint32_t power_generation_ = 0;  // bumped at power down: every answer on its way drops, scans included
  std::string hostname_;
  std::vector<network::AccessPoint> extra_networks_;
};

}  // namespace demo
