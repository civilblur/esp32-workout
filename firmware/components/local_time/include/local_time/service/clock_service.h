#pragma once
// Knows whether the clock is set, asks SNTP servers for the time, takes the time from an HTTP reply, and remembers
// the last date for when no time source answers.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include "calendar/date.h"
#include "local_time/port/system_time.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace local_time {

inline constexpr std::array<std::string_view, 2> kTimeServers{"ntp.netnod.se", "pool.ntp.org"};

// Who set the clock: already set at the start, an SNTP server, or a server's date header.
enum class ClockSetBy { system, sntp, date_header };

class ClockService {
 public:
  ClockService(shared::Clock& clock, shared::Scheduler& scheduler, shared::KvStore& clock_store, SystemTime& system_time);

  void start();  // loads the last date; a clock already set by the system counts as known
  void set_link_up(bool is_up);
  // Sets the clock when it is unknown, or at least 2 s off while SNTP has not synced it in the last 3 hours (never
  // after a recent sync: a cached reply's date is old); adds half the round trip and 500 ms (the header has whole
  // seconds). A date before 2025 or from 2100 on is ignored.
  void apply_server_time(int64_t server_unix_s, int64_t round_trip_ms);

  bool is_known() const { return is_known_; }
  // Both servers failed with the link up and the clock still unknown.
  bool is_date_fallback_due() const { return is_link_up_ && !is_known_ && have_both_failed_; }
  std::optional<calendar::Date> get_last_date() const { return last_date_; }

  std::function<void()> on_time_known;
  // Each time a source sets (or confirms) the clock, before on_time_known (the event log notes it).
  std::function<void(ClockSetBy)> on_clock_set;

 private:
  void begin_round(size_t server_index);
  void on_round_timeout(size_t server_index);
  void mark_known();
  void write_last_date();
  void run_daily_check();

  shared::Clock& clock_;
  shared::Scheduler& scheduler_;
  shared::KvStore& store_;
  SystemTime& system_time_;
  bool is_link_up_ = false;
  bool is_known_ = false;
  bool have_both_failed_ = false;
  bool is_daily_check_scheduled_ = false;
  uint32_t generation_ = 0;  // a posted job from an older round does nothing
  std::optional<int64_t> last_sntp_sync_ms_;  // uptime of SNTP's last sync this run
  std::optional<calendar::Date> last_date_;
};

}  // namespace local_time
