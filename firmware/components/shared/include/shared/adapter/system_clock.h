#pragma once
// The device's wall clock (the system time, set by SNTP or a server's date header) and its uptime (esp_timer). Device only;
// copied from esp32-music-display's shared/adapter/system_clock.cpp without its local time (local_time computes
// Stockholm's own; the device never sets TZ).
#include <cstdint>

#include "shared/port/clock.h"

namespace shared {

class SystemClock final : public Clock {
 public:
  int64_t get_unix_s() const override;
  int64_t get_unix_ms() const override;
  bool has_unix_ms() const override { return true; }
  int64_t get_uptime_ms() const override;
};

}  // namespace shared
