#pragma once

#include <optional>

#include "shared/port/clock.h"

// A clock the test sets and advances.
struct FakeClock final : shared::Clock {
  int64_t unix_s = 0;
  int64_t uptime_ms = 0;
  // Set: a clock that reads ms (unix_s follows it); none: whole seconds, read as the middle of the second.
  std::optional<int64_t> exact_unix_ms;
  int64_t get_unix_s() const override { return exact_unix_ms ? *exact_unix_ms / 1000 : unix_s; }
  int64_t get_unix_ms() const override { return exact_unix_ms ? *exact_unix_ms : unix_s * 1000 + 500; }
  bool has_unix_ms() const override { return exact_unix_ms.has_value(); }
  int64_t get_uptime_ms() const override { return uptime_ms; }
  void advance_s(int64_t seconds) { advance_ms(seconds * 1000); }
  void advance_ms(int64_t ms) {
    if (exact_unix_ms) {
      *exact_unix_ms += ms;
    } else {
      unix_s += ms / 1000;
    }
    uptime_ms += ms;
  }
};
