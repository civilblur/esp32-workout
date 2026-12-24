#include "network/model/network_list.h"

#include <algorithm>

namespace network {

std::vector<AccessPoint> make_network_list(std::vector<AccessPoint> scanned) {
  std::erase_if(scanned, [](const AccessPoint& point) { return point.ssid.empty(); });
  std::ranges::stable_sort(scanned, [](const AccessPoint& a, const AccessPoint& b) { return a.rssi_dbm > b.rssi_dbm; });
  std::vector<AccessPoint> list;
  for (AccessPoint& point : scanned) {
    const bool is_seen = std::ranges::any_of(list, [&](const AccessPoint& kept) { return kept.ssid == point.ssid; });
    if (!is_seen) {
      list.push_back(std::move(point));
    }
  }
  return list;
}

SignalLevel to_signal_level(int8_t rssi_dbm) {
  if (rssi_dbm >= -60) {
    return SignalLevel::strong;
  }
  return rssi_dbm >= -75 ? SignalLevel::fair : SignalLevel::weak;
}

}  // namespace network
