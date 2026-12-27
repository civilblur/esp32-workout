#pragma once
// The device's local_time::SystemTime (device only): settimeofday for the clock that shared::SystemClock reads, and
// lwIP's SNTP client (esp_netif_sntp) with the one server ClockService asks for (CONFIG_LWIP_SNTP_MAX_SERVERS 1:
// ClockService keeps the order ntp.netnod.se, then pool.ntp.org, itself). An answer never sets the clock: the adapter
// replaces lwIP's weak sntp_sync_time and hands the time to ClockService. So lwIP's sync status (sntp_get_sync_status,
// esp_netif_sntp_sync_wait) never reaches COMPLETED: don't wait on it. Copied from esp32-music-display's
// screen_schedule/adapter/time_sync.cpp. The device never sets TZ: local_time computes Stockholm's time itself.
// start_sntp and stop_sntp from the main loop; on_synced runs on lwIP's task (ClockService posts it on). One instance.
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

#include "local_time/port/system_time.h"

namespace local_time {

class SntpSystemTime final : public SystemTime {
 public:
  SntpSystemTime();
  SntpSystemTime(const SntpSystemTime&) = delete;
  SntpSystemTime& operator=(const SntpSystemTime&) = delete;

  void set_unix_ms(int64_t unix_ms) override;
  // Starts SNTP with `server`; a call with another server restarts it with that one, with the same server it only takes
  // the new callback (lwIP keeps asking while unsynced and syncs again every hour).
  void start_sntp(std::string_view server, std::function<void(int64_t unix_ms)> on_synced) override;
  void stop_sntp() override;  // nothing when not running

  static void on_sntp_synced(int64_t unix_ms);  // from sntp_sync_time, on lwIP's task

 private:

  bool is_started_ = false;  // main loop only
  std::string server_;       // the running server; SNTP keeps a pointer to its text
  std::mutex synced_mutex_;
  std::function<void(int64_t unix_ms)> on_synced_;  // guarded by synced_mutex_ (lwIP's task reads it)
};

}  // namespace local_time
