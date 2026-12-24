// Copied from esp32-music-display's network/adapter/esp_wifi_radio.cpp. Changes: callbacks go through the
// shared::Scheduler it is given (the reference used its free shared::post_job); the hostname comes in at construction
// (the default device name, from the MAC); scans mark enterprise networks as needs_enterprise_login.
#include "network/adapter/esp_wifi_radio.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "network/model/device_name.h"

namespace network {
namespace {

constexpr const char* kLogTag = "network";
constexpr uint16_t kScanRecordLimit = 30;  // more than the Wi-Fi list shows; the rest are dropped

esp_netif_t* sta_netif = nullptr;  // the one station interface, made by start_wifi_driver

// Reasons the driver gives when the password is wrong; any other reason is a drop or no answer. Not AUTH_EXPIRE: that
// is mostly an access point that did not answer the authentication (weak signal, a router restarting), and calling it
// a wrong password would have the user retype a correct one.
DisconnectReason to_disconnect_reason(uint8_t reason) {
  switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
      return DisconnectReason::auth_failed;
    default:
      return DisconnectReason::other;
  }
}

bool is_secured(wifi_auth_mode_t auth_mode) { return auth_mode != WIFI_AUTH_OPEN && auth_mode != WIFI_AUTH_OWE; }

// A username and password network (EAP): listed, but the device can't join it.
bool is_enterprise(wifi_auth_mode_t auth_mode) {
  switch (auth_mode) {
    case WIFI_AUTH_ENTERPRISE:
    case WIFI_AUTH_WPA3_ENT_192:
    case WIFI_AUTH_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA2_WPA3_ENTERPRISE:
    case WIFI_AUTH_WPA_ENTERPRISE:
      return true;
    default:
      return false;
  }
}

// Event task, after WIFI_EVENT_SCAN_DONE: the driver's records as access points (frees the driver's list).
std::vector<AccessPoint> get_scan_records() {
  uint16_t record_count = kScanRecordLimit;
  std::vector<wifi_ap_record_t> records(record_count);
  if (esp_wifi_scan_get_ap_records(&record_count, records.data()) != ESP_OK) record_count = 0;
  esp_wifi_clear_ap_list();  // records beyond kScanRecordLimit
  std::vector<AccessPoint> access_points;
  access_points.reserve(record_count);
  for (uint16_t index = 0; index < record_count; ++index) {
    const wifi_ap_record_t& record = records[index];
    const char* ssid = reinterpret_cast<const char*>(record.ssid);
    access_points.push_back({std::string(ssid, strnlen(ssid, sizeof record.ssid)), record.rssi,
                             is_secured(record.authmode), record.primary,
                             is_enterprise(record.authmode) ? Usability::needs_enterprise_login : Usability::usable});
  }
  return access_points;
}

std::string device_hostname;  // set_hostname's last name (main loop; read at the driver's start)

// Once per boot: netif, the default event loop, the station interface (hostname) and the driver in station mode.
// Credentials stay in RAM: NetworkService keeps them in NVS itself.
void start_wifi_driver(EspWifiRadio* radio, esp_event_handler_t on_event_posted) {
  ESP_ERROR_CHECK(esp_netif_init());
  const esp_err_t loop_result = esp_event_loop_create_default();
  if (loop_result != ESP_ERR_INVALID_STATE) ESP_ERROR_CHECK(loop_result);  // INVALID_STATE: someone made it already
  sta_netif = esp_netif_create_default_wifi_sta();
  ESP_ERROR_CHECK(esp_netif_set_hostname(sta_netif, device_hostname.c_str()));
  const wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init_config));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event_posted, radio, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event_posted, radio, nullptr));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_LOGI(kLogTag, "driver started, hostname %s", device_hostname.c_str());
}

}  // namespace

std::string read_default_device_name() {
  uint8_t mac[6] = {};
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return make_default_device_name("0000");
  char id[5];
  std::snprintf(id, sizeof id, "%02X%02X", mac[4], mac[5]);
  return make_default_device_name(id);
}

EspWifiRadio::EspWifiRadio(shared::Scheduler& scheduler, std::string_view hostname) : scheduler_(scheduler) {
  static bool is_driver_started = false;
  if (is_driver_started) {
    ESP_LOGE(kLogTag, "a second EspWifiRadio: the driver is already started");
    return;
  }
  is_driver_started = true;
  device_hostname = hostname;
  start_wifi_driver(this, on_esp_event_posted);
}

void EspWifiRadio::start_scan() {
  const esp_err_t result = esp_wifi_scan_start(nullptr, false);
  if (result == ESP_OK) return;
  // Busy, e.g. while a join is in flight: answer with no networks so the screen offers Scan again.
  ESP_LOGW(kLogTag, "scan not started: %s", esp_err_to_name(result));
  scheduler_.post_job([this] {
    if (on_scan_done) on_scan_done({});
  });
}

void EspWifiRadio::start_join(const WifiCredentials& credentials) {
  const uint32_t join_count = ++join_count_;
  if (is_join_active_ && esp_wifi_disconnect() == ESP_OK) is_leave_pending_ = true;
  is_join_active_ = true;

  wifi_config_t config{};
  std::memcpy(config.sta.ssid, credentials.ssid.data(), std::min(credentials.ssid.size(), sizeof config.sta.ssid));
  std::memcpy(config.sta.password, credentials.password.data(),
              std::min(credentials.password.size(), sizeof config.sta.password));  // 64 hex chars: no NUL needed
  config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // then the strongest access point with this ssid
  config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  config.sta.threshold.authmode = credentials.password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WEP;
  config.sta.pmf_cfg.capable = true;
  config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

  esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &config);
  if (result == ESP_OK) result = esp_wifi_connect();
  ESP_LOGI(kLogTag, "joining \"%s\"", credentials.ssid.c_str());  // never the password
  if (result == ESP_OK) return;
  ESP_LOGW(kLogTag, "join not started: %s", esp_err_to_name(result));
  scheduler_.post_job([this, join_count] { apply_disconnect(join_count, WIFI_REASON_UNSPECIFIED); });
}

void EspWifiRadio::stop_join() {
  ++join_count_;  // the disconnect it causes (and any answer of the stopped join) is dropped in apply_disconnect
  if (is_join_active_ && esp_wifi_disconnect() == ESP_OK) is_leave_pending_ = true;
  is_join_active_ = false;
  ESP_LOGI(kLogTag, "left the network");
}

void EspWifiRadio::stop_radio() {
  stop_join();
  const esp_err_t result = esp_wifi_stop();
  if (result != ESP_OK) ESP_LOGW(kLogTag, "radio not stopped: %s", esp_err_to_name(result));
  ESP_LOGI(kLogTag, "Wi-Fi off");
}

void EspWifiRadio::start_radio() {
  const esp_err_t result = esp_wifi_start();
  if (result != ESP_OK) ESP_LOGW(kLogTag, "radio not started: %s", esp_err_to_name(result));
  ESP_LOGI(kLogTag, "Wi-Fi on");
}

WifiTelemetry EspWifiRadio::get_wifi_telemetry() const {
  WifiTelemetry telemetry;
  wifi_ap_record_t access_point{};
  if (esp_wifi_sta_get_ap_info(&access_point) != ESP_OK) return telemetry;
  telemetry.rssi_dbm = access_point.rssi;
  esp_netif_ip_info_t ip_info{};
  if (sta_netif != nullptr && esp_netif_get_ip_info(sta_netif, &ip_info) == ESP_OK && ip_info.ip.addr != 0) {
    char ip_text[16];  // "255.255.255.255"
    esp_ip4addr_ntoa(&ip_info.ip, ip_text, sizeof ip_text);
    telemetry.ip_address = ip_text;
  }
  return telemetry;
}

void EspWifiRadio::on_esp_event_posted(void* arg, const char* event_base, int32_t event_id, void* event_data) {
  auto* radio = static_cast<EspWifiRadio*>(arg);
  const uint32_t join_count = radio->join_count_.load();
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE) {
    std::vector<AccessPoint> access_points = get_scan_records();
    ESP_LOGI(kLogTag, "scan done: %u networks", static_cast<unsigned>(access_points.size()));  // never their names
    radio->scheduler_.post_job([radio, access_points = std::move(access_points)]() mutable {
      if (radio->on_scan_done) radio->on_scan_done(std::move(access_points));
    });
  } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    const uint8_t reason = static_cast<const wifi_event_sta_disconnected_t*>(event_data)->reason;
    ESP_LOGI(kLogTag, "disconnected, reason %u", reason);
    radio->scheduler_.post_job([radio, join_count, reason] { radio->apply_disconnect(join_count, reason); });
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    ESP_LOGI(kLogTag, "connected, address " IPSTR,
             IP2STR(&static_cast<const ip_event_got_ip_t*>(event_data)->ip_info.ip));
    radio->scheduler_.post_job([radio, join_count] { radio->apply_got_ip(join_count); });
  }
}

void EspWifiRadio::apply_disconnect(uint32_t join_count, uint8_t reason) {
  if (reason == WIFI_REASON_ASSOC_LEAVE && is_leave_pending_) {
    is_leave_pending_ = false;  // the previous link, left by start_join
    return;
  }
  if (join_count != join_count_.load()) return;
  if (!is_join_active_) return;  // stop_join left on purpose (whatever reason the driver gives), or already reported
  is_join_active_ = false;
  if (on_wifi_event) on_wifi_event(WifiDisconnected{to_disconnect_reason(reason)});
}

void EspWifiRadio::apply_got_ip(uint32_t join_count) {
  if (join_count != join_count_.load()) return;
  is_leave_pending_ = false;
  if (on_wifi_event) on_wifi_event(WifiConnected{});
}

void EspWifiRadio::set_hostname(std::string_view hostname) {
  device_hostname = hostname;  // the driver's start uses it when it comes later
  if (sta_netif == nullptr) return;
  if (esp_netif_set_hostname(sta_netif, device_hostname.c_str()) != ESP_OK) ESP_LOGW(kLogTag, "hostname not set");
}

}  // namespace network
