#pragma once

#include <cstdint>

namespace shared {

// Wall clock (Unix seconds) and uptime.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual int64_t get_unix_s() const = 0;
  virtual int64_t get_uptime_ms() const = 0;
};

}  // namespace shared
