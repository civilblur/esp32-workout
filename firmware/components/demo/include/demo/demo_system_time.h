#pragma once
// A made-up system clock and SNTP client, for the simulator (the device build does not use it).
// It is also the app's wall clock (shared::Clock): unset, it reads the uptime as seconds since 1970 (a clock never
// set, which ClockService does not believe); SNTP "answers" 2 s after start_sntp with start_unix_s plus the uptime
// since it was made. Answers go through the scheduler, as the hardware's.
#include <cstdint>
#include <functional>
#include <string_view>

#include "local_time/port/system_time.h"
#include "shared/port/clock.h"
#include "shared/port/scheduler.h"

namespace demo {

inline constexpr uint32_t kDemoSntpSyncMs = 2000;

class DemoSystemTime final : public local_time::SystemTime, public shared::Clock {
 public:
  // start_unix_s: the time SNTP gives, as it is now. uptime: the uptime source (its get_uptime_ms only). is_set: the
  // clock is already set (a restart that kept the time), so ClockService knows it at once.
  DemoSystemTime(int64_t start_unix_s, const shared::Clock& uptime, shared::Scheduler& scheduler, bool is_set = true);

  void set_unix_ms(int64_t unix_ms) override;
  void start_sntp(std::string_view server, std::function<void(int64_t unix_ms)> on_synced) override;
  void stop_sntp() override;

  int64_t get_unix_s() const override;
  int64_t get_unix_ms() const override;
  bool has_unix_ms() const override { return true; }  // to the ms, as the device's clock (the rest readout ticks on the second)
  int64_t get_uptime_ms() const override { return uptime_.get_uptime_ms(); }

  bool is_set() const { return is_set_; }

 private:
  int64_t get_true_unix_ms() const;

  const shared::Clock& uptime_;
  shared::Scheduler& scheduler_;
  int64_t start_unix_ms_;
  int64_t start_uptime_ms_;
  bool is_set_;
  int64_t offset_ms_ = 0;  // unix ms = uptime ms + offset, once set
  uint32_t sntp_generation_ = 0;  // a sync on its way is dropped by stop_sntp
};

}  // namespace demo
