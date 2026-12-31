#pragma once

#include <cstdint>

namespace shared {

// Wall clock (Unix seconds, and ms where the source has them) and uptime.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual int64_t get_unix_s() const = 0;
  // A clock that reads whole seconds only: the middle of the second it shows.
  virtual int64_t get_unix_ms() const { return get_unix_s() * 1000 + 500; }
  // True where get_unix_ms reads the ms (the device's clock, the simulator's): record times are stamped to the ms.
  virtual bool has_unix_ms() const { return false; }
  virtual int64_t get_uptime_ms() const = 0;
};

}  // namespace shared
