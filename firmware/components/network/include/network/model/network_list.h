#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace network {

// usable: the device can join it (open, or a password). needs_enterprise_login: a username and password network (WPA2
// Enterprise), which the device cannot join; it is listed so the owner sees why.
enum class Usability { usable, needs_enterprise_login };

// One Wi-Fi network seen in a scan.
struct AccessPoint {
  std::string ssid;
  int8_t rssi_dbm;
  bool is_secured;
  uint8_t channel = 0;  // 1–14 (2.4 GHz); 0 = unknown
  Usability usability = Usability::usable;

  bool operator==(const AccessPoint&) const = default;
};

// Drops empty ssids, keeps the strongest per ssid, sorts strongest first.
std::vector<AccessPoint> make_network_list(std::vector<AccessPoint> scanned);

enum class SignalLevel { weak, fair, strong };

SignalLevel to_signal_level(int8_t rssi_dbm);  // >= -60 strong, >= -75 fair, else weak

}  // namespace network
