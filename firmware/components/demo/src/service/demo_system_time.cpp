#include "demo/demo_system_time.h"

#include <utility>

namespace demo {

DemoSystemTime::DemoSystemTime(int64_t start_unix_s, const shared::Clock& uptime, shared::Scheduler& scheduler,
                               bool is_set)
    : uptime_(uptime),
      scheduler_(scheduler),
      start_unix_ms_(start_unix_s * 1000),
      start_uptime_ms_(uptime.get_uptime_ms()),
      is_set_(is_set) {
  if (is_set_) offset_ms_ = start_unix_ms_ - start_uptime_ms_;
}

int64_t DemoSystemTime::get_true_unix_ms() const {
  return start_unix_ms_ + (uptime_.get_uptime_ms() - start_uptime_ms_);
}

void DemoSystemTime::set_unix_ms(int64_t unix_ms) {
  offset_ms_ = unix_ms - uptime_.get_uptime_ms();
  is_set_ = true;
}

void DemoSystemTime::start_sntp(std::string_view server, std::function<void(int64_t unix_ms)> on_synced) {
  (void)server;
  const uint32_t generation = ++sntp_generation_;
  scheduler_.post_delayed_job(kDemoSntpSyncMs, [this, generation, on_synced = std::move(on_synced)] {
    if (generation != sntp_generation_) return;
    if (on_synced) on_synced(get_true_unix_ms());
  });
}

void DemoSystemTime::stop_sntp() { ++sntp_generation_; }

int64_t DemoSystemTime::get_unix_s() const { return get_unix_ms() / 1000; }

int64_t DemoSystemTime::get_unix_ms() const {
  const int64_t uptime_ms = uptime_.get_uptime_ms();
  return is_set_ ? uptime_ms + offset_ms_ : uptime_ms;
}

}  // namespace demo
