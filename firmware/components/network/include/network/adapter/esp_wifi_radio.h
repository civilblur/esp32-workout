#pragma once
// The device's Wi-Fi: ESP-IDF station mode (copied from esp32-music-display's network/adapter/esp_wifi_radio.h). Scans
// report every network the driver saw (an enterprise one as needs_enterprise_login); a join reports WifiConnected once
// DHCP gives an address, or WifiDisconnected with the driver's reason mapped to auth_failed (wrong password) or other.
// Every callback is posted onto the main loop (the scheduler); call the methods on the main loop. One instance only:
// the constructor starts esp_netif, the default event loop and the Wi-Fi driver. The driver keeps no credentials in
// NVS (WIFI_STORAGE_RAM): NetworkService keeps the saved networks in `network/wifi` itself. Device only.
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "network/port/wifi_radio.h"
#include "shared/port/scheduler.h"

namespace network {

// The link as the health line shows it: nullopt / empty while not connected.
struct WifiTelemetry {
  std::optional<int8_t> rssi_dbm;
  std::string ip_address;  // e.g. "192.168.1.40"
};

// The chip's default device name (network::make_default_device_name): its factory MAC's last two bytes, read from
// eFuse (never written).
std::string read_default_device_name();

class EspWifiRadio final : public WifiRadio {
 public:
  // hostname: the DHCP hostname from the driver's start on (set before the driver starts).
  EspWifiRadio(shared::Scheduler& scheduler, std::string_view hostname);
  EspWifiRadio(const EspWifiRadio&) = delete;
  EspWifiRadio& operator=(const EspWifiRadio&) = delete;

  void start_scan() override;
  void start_join(const WifiCredentials& credentials) override;
  void set_hostname(std::string_view hostname) override;
  void stop_join() override;
  void stop_radio() override;   // esp_wifi_stop
  void start_radio() override;  // esp_wifi_start
  WifiTelemetry get_wifi_telemetry() const;

 private:
  // ESP-IDF event task: reads the event and posts its effect. Signature of esp_event_handler_t.
  static void on_esp_event_posted(void* arg, const char* event_base, int32_t event_id, void* event_data);
  // Main loop: a join's answer. Dropped when a newer join started after the event.
  void apply_disconnect(uint32_t join_count, uint8_t reason);
  void apply_got_ip(uint32_t join_count);

  shared::Scheduler& scheduler_;
  std::atomic<uint32_t> join_count_{0};  // read by the event task, so a stale answer can be told apart
  bool is_join_active_ = false;          // a join is in flight or connected: the next join disconnects first;
                                         // false: a disconnect is not reported (after stop_join)
  bool is_leave_pending_ = false;        // that disconnect's own WIFI_REASON_ASSOC_LEAVE is still to come
};

}  // namespace network
