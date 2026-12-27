#pragma once

#include <cstdint>
#include <functional>
#include <string_view>

namespace local_time {

// The system clock and the SNTP client. An SNTP answer never sets the clock by itself: it is handed to on_synced (Unix
// ms), which may run on any task, and ClockService decides.
class SystemTime {
 public:
  virtual ~SystemTime() = default;
  virtual void set_unix_ms(int64_t unix_ms) = 0;
  virtual void start_sntp(std::string_view server, std::function<void(int64_t unix_ms)> on_synced) = 0;
  virtual void stop_sntp() = 0;
};

}  // namespace local_time
