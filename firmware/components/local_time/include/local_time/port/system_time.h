#pragma once

#include <cstdint>
#include <functional>
#include <string_view>

namespace local_time {

// The system clock and the SNTP client. on_synced may run on any task.
class SystemTime {
 public:
  virtual ~SystemTime() = default;
  virtual void set_unix_ms(int64_t unix_ms) = 0;
  virtual void start_sntp(std::string_view server, std::function<void()> on_synced) = 0;
  virtual void stop_sntp() = 0;
};

}  // namespace local_time
