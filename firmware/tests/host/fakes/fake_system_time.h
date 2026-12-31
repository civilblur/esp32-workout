#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "fake_clock.h"
#include "local_time/port/system_time.h"

// A system clock and SNTP client the test drives. set_unix_ms moves the linked FakeClock, if any.
struct FakeSystemTime final : local_time::SystemTime {
  FakeClock* clock = nullptr;
  std::vector<int64_t> set_unix_ms_calls;
  std::vector<std::string> started_servers;
  int32_t stop_count = 0;
  bool is_sntp_running = false;
  std::function<void(int64_t unix_ms)> on_synced;

  void set_unix_ms(int64_t unix_ms) override {
    set_unix_ms_calls.push_back(unix_ms);
    if (clock != nullptr && clock->exact_unix_ms) clock->exact_unix_ms = unix_ms;
    if (clock != nullptr) clock->unix_s = unix_ms / 1000;
  }
  void start_sntp(std::string_view server, std::function<void(int64_t)> callback) override {
    started_servers.emplace_back(server);
    on_synced = std::move(callback);
    is_sntp_running = true;
  }
  void stop_sntp() override {
    ++stop_count;
    is_sntp_running = false;
  }
};
