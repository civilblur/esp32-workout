#include "local_time/service/clock_service.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#include "local_time/model/stockholm_time.h"

namespace local_time {
namespace {

constexpr const char* kLastDateKey = "last_date";
constexpr int64_t kPlausibleUnixS = 1735689600;   // 2025-01-01: an earlier clock was never set
constexpr int64_t kImplausibleUnixS = 4102444800;  // 2100-01-01: a later date is a broken header
constexpr uint32_t kServerWaitMs = 30 * 1000;
constexpr uint32_t kRetryMs = 60 * 60 * 1000;
constexpr uint32_t kDailyCheckMs = 60 * 60 * 1000;
constexpr int64_t kMaxOffsetMs = 2000;
// SNTP polls hourly (CONFIG_LWIP_SNTP_UPDATE_DELAY). A sync newer than three polls is trusted over any date header: a
// header can come from a cache (its origin's Date, plus an Age the client does not read) and would set the clock back.
constexpr int64_t kSntpTrustedMs = 3 * 60 * 60 * 1000;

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
  system_time_.start_sntp(kTimeServers[server_index], [this, generation] {
    scheduler_.post_job([this, generation] {
      last_sntp_sync_ms_ = clock_.get_uptime_ms();  // every sync, also SNTP's hourly ones after the round ended
      if (generation != generation_) return;
      ++generation_;  // cancels the timeout
      have_both_failed_ = false;
      if (on_clock_set) on_clock_set(ClockSetBy::sntp);
      mark_known();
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
  if (server_unix_s < kPlausibleUnixS || server_unix_s >= kImplausibleUnixS) return;
  if (is_known_ && last_sntp_sync_ms_ && clock_.get_uptime_ms() - *last_sntp_sync_ms_ < kSntpTrustedMs) return;
  const int64_t estimate_ms = server_unix_s * 1000 + round_trip_ms / 2 + 500;
  // The clock reads whole seconds: take the middle of the second it shows.
  const int64_t off_ms = std::llabs(estimate_ms - (clock_.get_unix_s() * 1000 + 500));
  if (is_known_ && off_ms < kMaxOffsetMs) return;
  system_time_.set_unix_ms(estimate_ms);
  if (on_clock_set) on_clock_set(ClockSetBy::date_header);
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
