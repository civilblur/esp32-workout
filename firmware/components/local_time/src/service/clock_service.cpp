#include "local_time/service/clock_service.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "local_time/model/stockholm_time.h"

namespace local_time {
namespace {

constexpr const char* kLastDateKey = "last_date";
constexpr const char* kServerProofKey = "server_proof";  // "1": the server's time waits for SNTP to agree
constexpr int64_t kPlausibleUnixS = 1735689600;   // 2025-01-01: an earlier clock was never set
constexpr int64_t kImplausibleUnixS = 4102444800;  // 2100-01-01: a later time is broken
constexpr uint32_t kServerWaitMs = 30 * 1000;
constexpr uint32_t kRetryMs = 60 * 60 * 1000;
constexpr uint32_t kDailyCheckMs = 60 * 60 * 1000;
constexpr int64_t kMinOffsetMs = 1000;  // a clock less off than this is left alone (SNTP, the date header)
// The workout server's samples (SL4): the best of the last 5, used when its round trip is at most 300 ms; a clock less
// than 50 ms off it is left alone. The best of 5 on the LAN has a round trip of about 10-40 ms: an error of 5-20 ms.
constexpr size_t kServerSamplesKept = 5;
constexpr int64_t kMaxServerRoundTripMs = 300;
constexpr int64_t kMinServerOffsetMs = 50;
// The most a server time may be off a recent SNTP answer: more is a broken or a false server.
constexpr int64_t kMaxServerOffsetMs = 5 * 60 * 1000;
// A source's time keeps the sources below it out for this long: three of SNTP's hourly polls
// (CONFIG_LWIP_SNTP_UPDATE_DELAY). A date header can come from a cache (its origin's Date, plus an Age the client does
// not read) and would set the clock back.
constexpr int64_t kTrustedMs = 3 * 60 * 60 * 1000;

// "YYYYMMDD", digits only.
std::optional<calendar::Date> parse_date(const std::string& text) {
  if (text.size() != 8) return std::nullopt;
  for (const char c : text) {
    if (c < '0' || c > '9') return std::nullopt;
  }
  const calendar::Date date{std::stoi(text.substr(0, 4)), std::stoi(text.substr(4, 2)), std::stoi(text.substr(6, 2))};
  if (!calendar::is_valid(date)) return std::nullopt;
  return date;
}

}  // namespace

ClockService::ClockService(shared::Clock& clock, shared::Scheduler& scheduler, shared::KvStore& clock_store,
                           SystemTime& system_time)
    : clock_(clock), scheduler_(scheduler), store_(clock_store), system_time_(system_time) {}

void ClockService::start() {
  if (const auto stored = store_.read_string(kLastDateKey)) last_date_ = parse_date(*stored);
  is_server_proof_needed_ = store_.read_string(kServerProofKey) == "1";
  if (clock_.get_unix_s() >= kPlausibleUnixS) {
    if (on_clock_set) on_clock_set(ClockSetBy::system);
    mark_known();
  }
}

void ClockService::set_link_up(bool is_up) {
  if (is_up == is_link_up_) return;
  is_link_up_ = is_up;
  ++generation_;
  if (is_up) {
    have_both_failed_ = false;
    begin_round(0);
  } else {
    system_time_.stop_sntp();
  }
}

void ClockService::begin_round(size_t server_index) {
  const uint32_t generation = ++generation_;
  system_time_.start_sntp(kTimeServers[server_index], [this, generation](int64_t unix_ms) {
    const int64_t answered_ms = clock_.get_uptime_ms();
    scheduler_.post_job([this, generation, unix_ms, answered_ms] {
      // An implausible answer is none: the round's timeout stays, and nothing is held against it.
      if (unix_ms < kPlausibleUnixS * 1000 || unix_ms >= kImplausibleUnixS * 1000) return;
      // every answer counts, also SNTP's hourly ones after the round ended
      const bool is_round_answer = generation == generation_;
      if (is_round_answer) {
        ++generation_;  // cancels the timeout
        have_both_failed_ = false;
      }
      const int64_t now_ms = clock_.get_uptime_ms();
      const int64_t now_unix_ms = unix_ms + (now_ms - answered_ms);
      sntp_time_at_ms_ = now_ms;
      sntp_unix_ms_ = now_unix_ms;
      offer_time(ClockSetBy::sntp, now_unix_ms, is_round_answer);
    });
  });
  scheduler_.post_delayed_job(kServerWaitMs, [this, generation, server_index] {
    if (generation == generation_) on_round_timeout(server_index);
  });
}

void ClockService::on_round_timeout(size_t server_index) {
  system_time_.stop_sntp();
  if (server_index + 1 < kTimeServers.size()) {
    begin_round(server_index + 1);
    return;
  }
  have_both_failed_ = true;
  const uint32_t generation = generation_;
  scheduler_.post_delayed_job(kRetryMs, [this, generation] {
    if (generation == generation_) begin_round(0);
  });
}

void ClockService::apply_server_time(int64_t server_unix_s, int64_t round_trip_ms) {
  // Checked before the sum: a broken header's seconds must not overflow it.
  if (server_unix_s < kPlausibleUnixS || server_unix_s >= kImplausibleUnixS) return;
  offer_time(ClockSetBy::date_header, server_unix_s * 1000 + round_trip_ms / 2 + 500, false);
}

void ClockService::apply_workout_server_time(int64_t unix_ms, int64_t round_trip_ms,
                                             std::optional<int64_t> received_uptime_ms) {
  if (unix_ms < kPlausibleUnixS * 1000 || unix_ms >= kImplausibleUnixS * 1000) return;
  const int64_t now_uptime_ms = clock_.get_uptime_ms();
  // The estimate holds at the moment the reply arrived (never later than now).
  const int64_t at_uptime_ms = std::min(received_uptime_ms.value_or(now_uptime_ms), now_uptime_ms);
  const int64_t estimate_ms = unix_ms + round_trip_ms / 2;
  if (is_recent(sntp_time_at_ms_)) {
    const int64_t expected_ms = sntp_unix_ms_ + (at_uptime_ms - *sntp_time_at_ms_);
    const int64_t off_ms = std::llabs(estimate_ms - expected_ms);
    if (off_ms > kMaxServerOffsetMs) {
      if (!is_server_time_refused_ && log) {
        log("clock: server time " + std::to_string(off_ms / 1000) + " s off SNTP, kept SNTP");
      }
      is_server_time_refused_ = true;
      return;
    }
    set_server_proof_needed(false);
  }
  if (is_server_proof_needed_) return;
  is_server_time_refused_ = false;
  server_samples_.push_back({estimate_ms, round_trip_ms, at_uptime_ms});
  // The bound holds for whichever sample is offered: a stored one (from before SNTP answered) is checked again.
  if (is_recent(sntp_time_at_ms_)) {
    const int64_t expected_ms = sntp_unix_ms_ + (now_uptime_ms - *sntp_time_at_ms_);
    std::erase_if(server_samples_, [&](const ServerSample& sample) {
      return std::llabs(sample.estimate_unix_ms + (now_uptime_ms - sample.at_uptime_ms) - expected_ms) >
             kMaxServerOffsetMs;
    });
  }
  if (server_samples_.size() > kServerSamplesKept) server_samples_.erase(server_samples_.begin());
  // The lowest round trip; of a tie, the newest.
  const ServerSample* best = &server_samples_.front();
  for (const ServerSample& sample : server_samples_) {
    if (sample.round_trip_ms <= best->round_trip_ms) best = &sample;
  }
  if (best->round_trip_ms > kMaxServerRoundTripMs) return;
  const bool is_news = !is_recent(server_time_at_ms_);
  server_time_at_ms_ = now_uptime_ms;
  offer_time(ClockSetBy::workout_server, best->estimate_unix_ms + (now_uptime_ms - best->at_uptime_ms), is_news);
}

void ClockService::require_server_proof(bool is_required) {
  server_samples_.clear();  // a new database or a new pairing: no sample of the old one counts
  if (is_required) {
    server_time_at_ms_.reset();  // the old database's server vouches for nothing now
    if (!is_server_proof_needed_ && log) log("clock: new server database, its time waits for SNTP");
  }
  set_server_proof_needed(is_required);
}

// A failed write keeps the flag for this run.
void ClockService::set_server_proof_needed(bool is_needed) {
  if (is_needed == is_server_proof_needed_) return;
  is_server_proof_needed_ = is_needed;
  if (!store_.write_string(kServerProofKey, is_needed ? "1" : "0") && log) log("clock: server proof not saved");
}

bool ClockService::is_recent(const std::optional<int64_t>& at_uptime_ms) const {
  return at_uptime_ms && clock_.get_uptime_ms() - *at_uptime_ms < kTrustedMs;
}

void ClockService::offer_time(ClockSetBy source, int64_t unix_ms, bool is_news) {
  if (unix_ms < kPlausibleUnixS * 1000 || unix_ms >= kImplausibleUnixS * 1000) return;
  // SNTP far off a clock the server set: the server was wrong, and outranks it no longer.
  if (source == ClockSetBy::sntp && std::llabs(unix_ms - clock_.get_unix_ms()) > kMaxServerOffsetMs) {
    server_time_at_ms_.reset();
    server_samples_.clear();
  }
  const bool is_outranked = (source != ClockSetBy::workout_server && is_recent(server_time_at_ms_)) ||
                            (source == ClockSetBy::date_header && is_recent(sntp_time_at_ms_));
  if (is_known_ && is_outranked) return;
  const int64_t min_offset_ms = source == ClockSetBy::workout_server ? kMinServerOffsetMs : kMinOffsetMs;
  const bool should_set = !is_known_ || std::llabs(unix_ms - clock_.get_unix_ms()) >= min_offset_ms;
  if (should_set) system_time_.set_unix_ms(unix_ms);
  if ((should_set || is_news) && on_clock_set) on_clock_set(source);
  mark_known();
}

void ClockService::mark_known() {
  const bool was_known = is_known_;
  is_known_ = true;
  have_both_failed_ = false;
  write_last_date();
  if (!is_daily_check_scheduled_) {
    is_daily_check_scheduled_ = true;
    scheduler_.post_delayed_job(kDailyCheckMs, [this] { run_daily_check(); });
  }
  if (!was_known && on_time_known) on_time_known();
}

void ClockService::run_daily_check() {
  write_last_date();
  scheduler_.post_delayed_job(kDailyCheckMs, [this] { run_daily_check(); });
}

void ClockService::write_last_date() {
  const calendar::Date today = to_stockholm(clock_.get_unix_s()).date;
  if (last_date_ == today) return;
  char text[16];
  std::snprintf(text, sizeof text, "%04d%02d%02d", static_cast<int>(today.year), static_cast<int>(today.month), static_cast<int>(today.day));
  if (store_.write_string(kLastDateKey, text)) last_date_ = today;
}

}  // namespace local_time
