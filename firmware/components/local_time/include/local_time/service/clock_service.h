#pragma once
// Knows whether the clock is set, takes the time from the workout server's replies, SNTP servers or an HTTP reply's
// date header, and remembers the last date for when no time source answers. The sources in order: the workout server,
// SNTP, the date header. A source sets the clock when it is unknown, or when it is at least 1 s off and no source above
// it set (or confirmed) the clock in the last 3 hours. A time before 2025 or from 2100 on is ignored. Two guards on
// the workout server, whose replies are not authenticated. SNTP bounds it: for 3 hours after an SNTP answer, a server
// time more than 5 minutes off that answer (carried on by the uptime, so server times can't walk the bound) is refused
// (logged once) and does not count as the server's time; and an SNTP answer more than 5 minutes off the clock ends the
// server's priority. Proof after a database change: require_server_proof.
// The workout server's time is filtered (shared live state, SL4): of its last 5 samples, each carried on by the uptime,
// the one with the lowest round trip is the server's time; it sets the clock when that round trip is at most 300 ms and
// the clock is at least 50 ms off it. Only slow samples set nothing.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "calendar/date.h"
#include "local_time/port/system_time.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace local_time {

inline constexpr std::array<std::string_view, 2> kTimeServers{"ntp.netnod.se", "pool.ntp.org"};

// Who set the clock: already set at the start, an SNTP server, a server's date header, or the workout server.
enum class ClockSetBy { system, sntp, date_header, workout_server };

class ClockService {
 public:
  ClockService(shared::Clock& clock, shared::Scheduler& scheduler, shared::KvStore& clock_store, SystemTime& system_time);

  void start();  // loads the last date; a clock already set by the system counts as known
  void set_link_up(bool is_up);
  // A date header: adds half the round trip and 500 ms (the header has whole seconds). Never after a recent SNTP answer:
  // a cached reply's date is old.
  void apply_server_time(int64_t server_unix_s, int64_t round_trip_ms);
  // The workout server's time (X-Server-Time-Ms): adds half the round trip, and goes among the last samples (above).
  // Only from a reply known to be the server's: it outranks every other source.
  // received_uptime_ms: when the reply arrived (nullopt: now); the sample is dated by it.
  void apply_workout_server_time(int64_t unix_ms, int64_t round_trip_ms,
                                 std::optional<int64_t> received_uptime_ms = std::nullopt);

  // true: the server's database changed under the pairing, so its time is not taken until one agrees with a recent
  // SNTP answer. false: the owner paired, which vouches for the server. Kept in the clock's store over a restart.
  void require_server_proof(bool is_required);

  bool is_known() const { return is_known_; }
  // Both servers failed with the link up and the clock still unknown.
  bool is_date_fallback_due() const { return is_link_up_ && !is_known_ && have_both_failed_; }
  std::optional<calendar::Date> get_last_date() const { return last_date_; }

  std::function<void()> on_time_known;
  // Before on_time_known, for the event log: each time a source sets the clock; also when an SNTP round's answer
  // confirms it, and when the workout server confirms it after 3 hours or more without it.
  std::function<void(ClockSetBy)> on_clock_set;
  std::function<void(std::string_view)> log;  // a server time it refuses: once, until it takes one again

 private:
  void begin_round(size_t server_index);
  void on_round_timeout(size_t server_index);
  // Applies the order of sources to a time; is_news: tell on_clock_set even when the clock is only confirmed.
  void offer_time(ClockSetBy source, int64_t unix_ms, bool is_news);
  void set_server_proof_needed(bool is_needed);
  bool is_recent(const std::optional<int64_t>& at_uptime_ms) const;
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
  std::optional<int64_t> server_time_at_ms_;  // uptime of the workout server's last time this run
  std::optional<int64_t> sntp_time_at_ms_;    // uptime of SNTP's last answer this run, also one that was ignored
  int64_t sntp_unix_ms_ = 0;  // what SNTP's last answer said, at sntp_time_at_ms_: the bound on the server's time
  bool is_server_time_refused_ = false;
  bool is_server_proof_needed_ = false;
  std::optional<calendar::Date> last_date_;
  struct ServerSample {
    int64_t estimate_unix_ms = 0;  // the server's time + half the round trip, at at_uptime_ms
    int64_t round_trip_ms = 0;
    int64_t at_uptime_ms = 0;
  };
  std::vector<ServerSample> server_samples_;  // the last kServerSamplesKept, oldest first
};

}  // namespace local_time
