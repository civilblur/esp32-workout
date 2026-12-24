#include "local_time/adapter/sntp_system_time.h"

#include <sys/time.h>

#include <utility>

#include "esp_log.h"
#include "esp_netif_sntp.h"

namespace local_time {
namespace {

constexpr const char* kLogTag = "sntp";

SntpSystemTime* instance = nullptr;  // SNTP's callback has no argument: the one instance

}  // namespace

SntpSystemTime::SntpSystemTime() { instance = this; }

void SntpSystemTime::on_sntp_synced() {
  if (instance == nullptr) return;
  std::function<void()> on_synced;
  {
    const std::lock_guard lock(instance->synced_mutex_);
    on_synced = instance->on_synced_;
  }
  if (on_synced) on_synced();
}

void SntpSystemTime::set_unix_ms(int64_t unix_ms) {
  const timeval now{.tv_sec = static_cast<time_t>(unix_ms / 1000),
                    .tv_usec = static_cast<suseconds_t>((unix_ms % 1000) * 1000)};
  settimeofday(&now, nullptr);
}

void SntpSystemTime::start_sntp(std::string_view server, std::function<void()> on_synced) {
  {
    const std::lock_guard lock(synced_mutex_);
    on_synced_ = std::move(on_synced);
  }
  if (is_started_ && server_ == server) return;
  stop_sntp();
  server_ = std::string(server);
  esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(server_.c_str());
  config.sync_cb = [](struct timeval*) { on_sntp_synced(); };
  const esp_err_t result = esp_netif_sntp_init(&config);
  if (result != ESP_OK) {
    ESP_LOGW(kLogTag, "not started: %s", esp_err_to_name(result));  // ClockService's next round tries again
    return;
  }
  is_started_ = true;
  ESP_LOGI(kLogTag, "asking %s", server_.c_str());
}

void SntpSystemTime::stop_sntp() {
  if (!is_started_) return;
  esp_netif_sntp_deinit();
  is_started_ = false;
  ESP_LOGI(kLogTag, "stopped");
}

}  // namespace local_time
