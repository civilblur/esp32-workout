#include "demo/demo_wifi_radio.h"

#include <utility>
#include <vector>

namespace demo {
namespace {

using network::AccessPoint;
using network::Usability;

const std::vector<AccessPoint>& get_demo_networks() {
  static const std::vector<AccessPoint> networks{
      {"Hemma", -52, true, 6, Usability::usable},
      {"Grannen", -82, false, 11, Usability::usable},
      {"Kontoret", -66, true, 1, Usability::needs_enterprise_login},
  };
  return networks;
}

}  // namespace

DemoWifiRadio::DemoWifiRadio(shared::Scheduler& scheduler) : scheduler_(scheduler) {}

// A scan answer is dropped only when the radio powers down; a join answer also when the link is left or replaced.
void DemoWifiRadio::answer_later(std::function<void()> answer, bool is_join) {
  scheduler_.post_job([this, is_join, power_generation = power_generation_, join_generation = join_generation_,
                       answer = std::move(answer)] {
    if (power_generation != power_generation_ || !is_powered_) return;
    if (is_join && join_generation != join_generation_) return;
    answer();
  });
}

void DemoWifiRadio::start_scan() {
  ++scan_count_;
  if (!is_powered_) return;
  answer_later([this] {
    std::vector<AccessPoint> heard = get_demo_networks();
    heard.insert(heard.end(), extra_networks_.begin(), extra_networks_.end());
    if (on_scan_done) on_scan_done(std::move(heard));
  }, false);
}

void DemoWifiRadio::start_join(const network::WifiCredentials& credentials) {
  ++join_count_;
  if (!is_powered_) return;
  ++join_generation_;  // a join in flight is replaced
  std::vector<AccessPoint> known = get_demo_networks();
  known.insert(known.end(), extra_networks_.begin(), extra_networks_.end());
  const AccessPoint* found = nullptr;
  for (const AccessPoint& network : known) {
    if (network.ssid == credentials.ssid) found = &network;
  }
  const bool is_usable = found != nullptr && found->usability == Usability::usable;
  const bool is_locked_usable = is_usable && found->is_secured;
  const bool is_connected =
      !is_router_down_ && is_usable && (!found->is_secured || credentials.password == kDemoWifiPassword);
  answer_later([this, is_connected, is_locked_usable] {
    is_connected_ = is_connected;
    if (!on_wifi_event) return;
    if (is_connected) {
      on_wifi_event(network::WifiConnected{});
    } else {
      const bool is_wrong_password = is_locked_usable && !is_router_down_  /* a locked network refuses a wrong password, as Hemma */;
      on_wifi_event(network::WifiDisconnected{is_wrong_password ? network::DisconnectReason::auth_failed
                                                                : network::DisconnectReason::other});
    }
  }, true);
}

void DemoWifiRadio::stop_join() {
  ++join_generation_;
  is_connected_ = false;
}

void DemoWifiRadio::set_router_down(bool is_down) {
  is_router_down_ = is_down;
  if (!is_down || !is_connected_) return;
  is_connected_ = false;
  ++join_generation_;  // a join answer on its way drops
  answer_later([this] {
    if (on_wifi_event) on_wifi_event(network::WifiDisconnected{network::DisconnectReason::other});
  }, false);
}

void DemoWifiRadio::stop_radio() {
  ++power_generation_;
  ++join_generation_;
  is_powered_ = false;
  is_connected_ = false;
}

void DemoWifiRadio::start_radio() { is_powered_ = true; }

}  // namespace demo
