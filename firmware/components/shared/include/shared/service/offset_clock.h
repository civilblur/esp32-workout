#pragma once
// The app's wall clock (AppPorts::clock): the device's clock plus an offset the test builds' `clock-jump` sets, so the
// app lives as at another time while the real clock runs on (docs/DEVELOPMENT.md, "Simulating the day on the board").
// Everything that reads the app's clock (the day, the 03:30 trips ask, the morning, the seen dates, red days, the close
// timers, the screen) sees the jumped time; the uptime stays the real one. The offset is never stored: a restart starts
// without it. Without a jump it reads the inner clock as it is. Pure.
#include <cstdint>

#include "shared/port/clock.h"

namespace shared {

class OffsetClock final : public Clock {
 public:
  explicit OffsetClock(const Clock& inner) : inner_(inner) {}

  int64_t get_unix_s() const override { return inner_.get_unix_s() + offset_s_; }
  int64_t get_uptime_ms() const override { return inner_.get_uptime_ms(); }

  // From now on the clock reads target_unix_s, then runs on with the real one.
  void jump_to(int64_t target_unix_s);
  void clear_offset();
  bool has_offset() const { return has_offset_; }
  int64_t get_offset_s() const { return offset_s_; }

 private:
  const Clock& inner_;
  int64_t offset_s_ = 0;
  bool has_offset_ = false;
};

}  // namespace shared
