#pragma once

#include <vector>

#include "network/port/wifi_radio.h"

// WifiRadio that records scans and joins; the test answers through on_scan_done / on_wifi_event.
class FakeWifiRadio final : public network::WifiRadio {
 public:
  std::vector<network::WifiCredentials> joined;
  int scan_count = 0;
  int stop_count = 0;
  bool is_powered = true;

  void start_scan() override { ++scan_count; }
  void start_join(const network::WifiCredentials& credentials) override { joined.push_back(credentials); }
  void stop_join() override { ++stop_count; }
  void stop_radio() override { is_powered = false; }
  void start_radio() override { is_powered = true; }
};
