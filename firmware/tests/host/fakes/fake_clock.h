#pragma once

#include "shared/port/clock.h"

// A clock the test sets and advances.
struct FakeClock final : shared::Clock {
  int64_t unix_s = 0;
  int64_t uptime_ms = 0;
  int64_t get_unix_s() const override { return unix_s; }
  int64_t get_uptime_ms() const override { return uptime_ms; }
  void advance_s(int64_t seconds) {
    unix_s += seconds;
    uptime_ms += seconds * 1000;
  }
};
