#pragma once

#include <functional>
#include <string_view>
#include <vector>

#include "network/model/network_list.h"
#include "network/model/wifi_credentials.h"
#include "network/model/wifi_link.h"

namespace network {

// The Wi-Fi hardware. Callbacks run on the main loop. `on_wifi_event` reports WifiConnected and WifiDisconnected;
// NetworkService applies WifiJoinStarted itself when the user starts a join.
class WifiRadio {
 public:
  virtual ~WifiRadio() = default;
  virtual void start_scan() = 0;
  virtual void start_join(const WifiCredentials& credentials) = 0;
  // Leaves the network on purpose: disconnects the link or stops a join in flight. Reports nothing: no
  // WifiDisconnected for it, and a join answer still on its way is dropped.
  virtual void stop_join() = 0;
  // Wi-Fi off: leaves the network as stop_join does, then powers the radio down (reports nothing). start_radio
  // powers it up again; the radio starts powered.
  virtual void stop_radio() = 0;
  virtual void start_radio() = 0;
  // The name it gives the network (DHCP hostname, network::make_device_name): sent from the next connect on.
  virtual void set_hostname(std::string_view hostname) { (void)hostname; }
  std::function<void(std::vector<AccessPoint>)> on_scan_done;
  std::function<void(const WifiEvent&)> on_wifi_event;
};

}  // namespace network
