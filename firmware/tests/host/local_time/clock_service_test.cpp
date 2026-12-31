#include <doctest/doctest.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "calendar/date.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_scheduler.h"
#include "fakes/fake_system_time.h"
#include "fakes/memory_kv_store.h"
#include "local_time/service/clock_service.h"

using namespace local_time;

namespace {
int64_t utc(int y, int m, int d, int h, int min) {
  return static_cast<int64_t>(calendar::to_day_number({y, m, d})) * 86400 + h * 3600 + min * 60;
}

struct Rig {
  FakeClock clock;
  FakeScheduler scheduler;
  MemoryKvStore store;
  FakeSystemTime system_time;
  ClockService service{clock, scheduler, store, system_time};
  int32_t known_count = 0;
  Rig() {
    system_time.clock = &clock;
    service.on_time_known = [this] { ++known_count; };
    service.on_clock_set = [this](ClockSetBy by) { set_by.push_back(by); };
    service.log = [this](std::string_view line) { log_lines.emplace_back(line); };
  }
  std::vector<ClockSetBy> set_by;
  std::vector<std::string> log_lines;

  // An SNTP answer of `unix_ms`, handled on the main loop at once.
  void sync_sntp(int64_t unix_ms) {
    system_time.on_synced(unix_ms);
    scheduler.run_due();
  }
  // What the clock reads now, as an answer that agrees with it.
  int64_t get_read_ms() const { return clock.get_unix_ms(); }
};
}  // namespace

TEST_CASE("a date header sets an unknown clock, then only when 1 s off") {
  Rig rig;
  rig.service.start();
  CHECK_FALSE(rig.service.is_known());
  const int64_t t = utc(2026, 12, 5, 16, 0);
  rig.service.apply_server_time(t, 200);
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);
  CHECK(rig.system_time.set_unix_ms_calls[0] == t * 1000 + 100 + 500);
  CHECK(rig.service.is_known());
  CHECK(rig.known_count == 1);
  CHECK(rig.service.get_last_date() == calendar::Date{2026, 12, 5});

  // clock shows t (taken as t + 0.5 s); estimate for server time t + k is t + k + 0.5 s
  rig.service.apply_server_time(t, 0);  // as the clock reads
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
  rig.service.apply_server_time(t + 1, 0);  // 1 s off
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.known_count == 1);
}

TEST_CASE("a synced clock stays put for a reply's header wait") {
  // HttpResponse::round_trip_ms is the header wait only (the device's client starts it after connect and TLS): a slow
  // 1.5 s wait puts the estimate 0.75 s late, under the 1 s rule, so an SNTP-set clock is not moved.
  Rig rig;
  const int64_t t = utc(2026, 12, 5, 16, 0);
  rig.clock.unix_s = t;
  rig.service.start();
  REQUIRE(rig.service.is_known());
  rig.service.apply_server_time(t, 1500);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
}

TEST_CASE("a server date before 2025 is ignored") {
  Rig rig;
  rig.service.start();
  rig.service.apply_server_time(0, 0);
  CHECK_FALSE(rig.service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls.empty());
}

TEST_CASE("a server date from 2100 on is ignored") {
  Rig rig;
  rig.service.start();
  rig.service.apply_server_time(utc(2100, 1, 1, 0, 0), 0);
  CHECK_FALSE(rig.service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls.empty());
}

TEST_CASE("an SNTP-synced clock is never moved by a date header until SNTP has been silent for 3 hours") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  const int64_t t = utc(2026, 12, 5, 16, 0);
  rig.clock.unix_s = t;
  rig.sync_sntp(rig.get_read_ms());
  REQUIRE(rig.service.is_known());
  rig.system_time.set_unix_ms_calls.clear();  // the first answer set the unknown clock
  rig.service.apply_server_time(t - 60, 0);  // a cached reply, a minute old
  rig.service.apply_server_time(t + 60, 0);
  CHECK(rig.system_time.set_unix_ms_calls.empty());

  // SNTP's hourly polls keep the clock trusted (their callback comes from the round that already ended)
  rig.clock.advance_s(2 * 3600);
  rig.sync_sntp(rig.get_read_ms());
  rig.clock.advance_s(2 * 3600);
  rig.service.apply_server_time(rig.clock.unix_s - 60, 0);
  CHECK(rig.system_time.set_unix_ms_calls.empty());

  // no sync for 3 hours: the header may correct the clock again
  rig.clock.advance_s(3600);
  rig.service.apply_server_time(rig.clock.unix_s + 10, 0);
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("a clock the system set but SNTP never synced takes a date header 1 s or more off") {
  Rig rig;
  const int64_t t = utc(2026, 12, 5, 16, 0);
  rig.clock.unix_s = t;
  rig.service.start();
  REQUIRE(rig.service.is_known());
  rig.service.apply_server_time(t + 30, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("a clock the system already set is known at start") {
  Rig rig;
  rig.clock.unix_s = utc(2026, 12, 5, 16, 0);
  rig.service.start();
  CHECK(rig.service.is_known());
  CHECK(rig.known_count == 1);
}

TEST_CASE("no SNTP answer in 30 s moves to the next server; both failed: date fallback due") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  REQUIRE(rig.system_time.started_servers.size() == 1);
  CHECK(rig.system_time.started_servers[0] == "ntp.netnod.se");
  rig.scheduler.advance_ms(29999);
  CHECK(rig.system_time.started_servers.size() == 1);
  CHECK_FALSE(rig.service.is_date_fallback_due());
  rig.scheduler.advance_ms(1);
  REQUIRE(rig.system_time.started_servers.size() == 2);
  CHECK(rig.system_time.started_servers[1] == "pool.ntp.org");
  CHECK_FALSE(rig.service.is_date_fallback_due());
  rig.scheduler.advance_ms(30000);
  CHECK(rig.service.is_date_fallback_due());
  CHECK_FALSE(rig.system_time.is_sntp_running);
  // back to the first server after an hour
  rig.scheduler.advance_ms(3600000);
  CHECK(rig.system_time.started_servers.size() == 3);
  CHECK(rig.system_time.started_servers[2] == "ntp.netnod.se");
}

TEST_CASE("an SNTP answer makes the time known and cancels the timeout") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.clock.unix_s = utc(2026, 12, 5, 16, 0);
  rig.sync_sntp(rig.get_read_ms());
  CHECK(rig.service.is_known());
  CHECK(rig.known_count == 1);
  rig.scheduler.advance_ms(60000);
  CHECK(rig.system_time.started_servers.size() == 1);
  CHECK_FALSE(rig.service.is_date_fallback_due());
}

TEST_CASE("clock: an implausible SNTP answer leaves the round running and is no reference") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.sync_sntp(1000);  // 1970
  CHECK_FALSE(rig.service.is_known());
  rig.scheduler.advance_ms(30000);
  REQUIRE(rig.system_time.started_servers.size() == 2);
  CHECK(rig.system_time.started_servers[1] == "pool.ntp.org");
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000;
  rig.service.apply_workout_server_time(t_ms, 0);  // not held against the 1970 answer
  CHECK(rig.service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{t_ms});
}

TEST_CASE("link down stops SNTP and the date fallback needs the link") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.scheduler.advance_ms(60000);
  REQUIRE(rig.service.is_date_fallback_due());
  rig.service.set_link_up(false);
  CHECK_FALSE(rig.service.is_date_fallback_due());
  rig.scheduler.advance_ms(7200000);
  CHECK(rig.system_time.started_servers.size() == 2);
}

TEST_CASE("last date is loaded and written at most once a day") {
  Rig rig;
  rig.store.write_string("last_date", "20261204");
  const size_t before = rig.store.get_write_count();
  rig.service.start();
  CHECK(rig.service.get_last_date() == calendar::Date{2026, 12, 4});
  CHECK(rig.store.get_write_count() == before);
  rig.service.apply_server_time(utc(2026, 12, 5, 16, 0), 0);
  CHECK(rig.store.get_write_count() == before + 1);
  rig.scheduler.advance_ms(3 * 3600 * 1000);  // hourly checks the same day
  rig.clock.advance_s(3 * 3600);
  CHECK(rig.store.get_write_count() == before + 1);
  rig.clock.advance_s(24 * 3600);
  rig.scheduler.advance_ms(3600 * 1000);
  CHECK(rig.store.get_write_count() == before + 2);
  CHECK(rig.service.get_last_date() == calendar::Date{2026, 12, 6});
}

TEST_CASE("server time sets an unknown clock") {
  Rig rig;
  rig.service.start();
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000 + 250;
  rig.service.apply_workout_server_time(t_ms, 200);
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{t_ms + 100});  // + half the round trip
  CHECK(rig.service.is_known());
  CHECK(rig.known_count == 1);
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::workout_server});
}

TEST_CASE("server time moves a known clock only when 50 ms off, and is noted once while trusted") {
  Rig rig;
  rig.clock.unix_s = utc(2026, 12, 5, 16, 0);
  rig.service.start();
  rig.set_by.clear();
  const int64_t read_ms = rig.get_read_ms();
  rig.service.apply_workout_server_time(read_ms + 49, 0);
  rig.service.apply_workout_server_time(read_ms - 49, 0);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::workout_server});  // the first confirms it
  rig.service.apply_workout_server_time(read_ms + 50, 0);
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{read_ms + 50});
  CHECK(rig.set_by.size() == 2);
}

TEST_CASE("an implausible server time is ignored") {
  Rig rig;
  rig.service.start();
  rig.service.apply_workout_server_time(0, 0);
  rig.service.apply_workout_server_time(utc(2100, 1, 1, 0, 0) * 1000, 0);
  CHECK_FALSE(rig.service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls.empty());
}

TEST_CASE("sntp within 3 h of server time is ignored") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000 + 500;
  rig.service.apply_workout_server_time(t_ms, 0);
  rig.sync_sntp(t_ms + 60'000);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::workout_server});
  rig.scheduler.advance_ms(60'000);  // it answered: no move to the next server
  CHECK(rig.system_time.started_servers.size() == 1);

  // a confirming server reply keeps the trust going
  rig.clock.advance_s(2 * 3600);
  rig.service.apply_workout_server_time(rig.get_read_ms(), 0);
  rig.clock.advance_s(2 * 3600);
  rig.sync_sntp(rig.get_read_ms() + 60'000);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("sntp after 3 h without the server sets it") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000 + 500, 0);
  rig.clock.advance_s(3 * 3600);
  const int64_t sntp_ms = rig.get_read_ms() + 5'000;
  rig.sync_sntp(sntp_ms);
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.system_time.set_unix_ms_calls[1] == sntp_ms);
  CHECK(rig.set_by.back() == ClockSetBy::sntp);
}

TEST_CASE("an SNTP answer under 1 s off leaves the clock, and counts the wait for the main loop") {
  Rig rig;
  rig.clock.unix_s = utc(2026, 12, 5, 16, 0);
  rig.service.start();  // known: the system already set it
  rig.service.set_link_up(true);
  rig.set_by.clear();
  rig.sync_sntp(rig.get_read_ms() + 999);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::sntp});

  const int64_t sntp_ms = rig.get_read_ms() + 10'000;
  rig.system_time.on_synced(sntp_ms);
  rig.clock.uptime_ms += 400;  // the main loop was busy
  rig.scheduler.run_due();
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{sntp_ms + 400});
}

TEST_CASE("date header never beats sntp or server within 3 h") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000 + 500, 0);
  rig.clock.advance_s(3 * 3600 - 1);
  rig.service.apply_server_time(rig.clock.unix_s + 60, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.sync_sntp(rig.get_read_ms());  // ignored (the server is trusted), yet it keeps the header out
  rig.clock.advance_s(3600);
  rig.service.apply_server_time(rig.clock.unix_s + 60, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.clock.advance_s(2 * 3600);
  rig.service.apply_server_time(rig.clock.unix_s + 60, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.set_by.back() == ClockSetBy::date_header);
}

TEST_CASE("a server time over 5 min off a recent SNTP clock is refused, and SNTP keeps the clock") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.sync_sntp(utc(2026, 12, 5, 16, 0) * 1000 + 500);
  rig.service.apply_workout_server_time(rig.get_read_ms() + 600'000, 0);
  rig.service.apply_workout_server_time(rig.get_read_ms() - 600'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::sntp});
  CHECK(rig.log_lines == std::vector<std::string>{"clock: server time 600 s off SNTP, kept SNTP"});  // once
  rig.sync_sntp(rig.get_read_ms() + 5'000);  // the refused time does not outrank SNTP
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
}

TEST_CASE("a server time within 5 min of a recent SNTP clock is taken") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.sync_sntp(utc(2026, 12, 5, 16, 0) * 1000 + 500);
  rig.service.apply_workout_server_time(rig.get_read_ms() + 300'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.log_lines.empty());
}

TEST_CASE("an SNTP answer bounds the server's time for 3 h, also one that was ignored") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000 + 500, 0);
  rig.sync_sntp(rig.get_read_ms() + 60'000);  // ignored: the server is trusted
  rig.service.apply_workout_server_time(rig.get_read_ms() + 600'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.clock.advance_s(3 * 3600);
  rig.service.apply_workout_server_time(rig.get_read_ms() + 600'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
}

TEST_CASE("server times creeping away from one SNTP answer are refused past the bound") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  const int64_t sntp_ms = utc(2026, 12, 5, 16, 0) * 1000 + 500;
  rig.sync_sntp(sntp_ms);
  for (int64_t step = 1; step <= 5; ++step) {
    rig.clock.advance_s(60);
    rig.service.apply_workout_server_time(sntp_ms + step * 60'000 + step * 300'000, 0);
  }
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{sntp_ms, sntp_ms + 360'000});  // only the first
}

TEST_CASE("an SNTP answer far off a server-set clock wins") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000 + 500;
  rig.service.apply_workout_server_time(t_ms + 600'000, 0);  // the first source, and 10 minutes wrong
  rig.sync_sntp(t_ms);
  CHECK(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{t_ms + 600'000, t_ms});
  CHECK(rig.set_by.back() == ClockSetBy::sntp);
  rig.service.apply_workout_server_time(t_ms + 600'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  rig.sync_sntp(t_ms + 2'000);  // the server no longer outranks it
  CHECK(rig.system_time.set_unix_ms_calls.size() == 3);
}

TEST_CASE("after a database change the server's time waits for SNTP to agree") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000 + 500;
  rig.service.require_server_proof(true);
  rig.service.apply_workout_server_time(t_ms, 0);
  CHECK_FALSE(rig.service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls.empty());

  rig.sync_sntp(t_ms);
  rig.service.apply_workout_server_time(t_ms + 600'000, 0);  // disagrees: still unproven
  rig.clock.advance_s(3 * 3600);
  rig.service.apply_workout_server_time(rig.get_read_ms() + 2'000, 0);  // no recent SNTP answer
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.sync_sntp(rig.get_read_ms());
  rig.service.apply_workout_server_time(rig.get_read_ms() + 2'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  rig.clock.advance_s(3 * 3600);  // proven: it needs SNTP no more
  rig.service.apply_workout_server_time(rig.get_read_ms() + 2'000, 0);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 3);
}

TEST_CASE("pairing again ends the wait for proof") {
  Rig rig;
  rig.service.start();
  rig.service.require_server_proof(true);
  rig.service.require_server_proof(false);
  rig.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000, 0);
  CHECK(rig.service.is_known());
}

TEST_CASE("the wait for proof is kept over a restart, and written only when it changes") {
  Rig rig;
  rig.service.start();
  const size_t before = rig.store.get_write_count();
  rig.service.require_server_proof(false);  // nothing to change
  CHECK(rig.store.get_write_count() == before);
  rig.service.require_server_proof(true);
  CHECK(rig.store.get_write_count() == before + 1);
  const int64_t t_ms = utc(2026, 12, 5, 16, 0) * 1000;

  ClockService waiting{rig.clock, rig.scheduler, rig.store, rig.system_time};
  waiting.start();
  waiting.apply_workout_server_time(t_ms, 0);
  CHECK_FALSE(waiting.is_known());
  waiting.require_server_proof(false);

  ClockService paired{rig.clock, rig.scheduler, rig.store, rig.system_time};
  paired.start();
  paired.apply_workout_server_time(t_ms, 0);
  CHECK(paired.is_known());
}

TEST_CASE("a database change ends the server's priority over SNTP") {
  Rig rig;
  rig.service.start();
  rig.service.set_link_up(true);
  rig.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000 + 500, 0);
  rig.service.require_server_proof(true);
  rig.sync_sntp(rig.get_read_ms() + 5'000);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
}

// SL4: the board's clock within ~50 ms of the server's, from the best of the last five server samples.
namespace {

// A known clock that reads ms; the server is `offset_ms` ahead of it.
struct ExactRig : Rig {
  ExactRig() {
    clock.exact_unix_ms = utc(2026, 12, 5, 16, 0) * 1000 + 123;
    clock.unix_s = *clock.exact_unix_ms / 1000;
    service.start();
    set_by.clear();
  }
  // A server reply `round_trip_ms` long whose estimate (its time + half the round trip) is `off_ms` from the clock.
  void sample(int64_t off_ms, int64_t round_trip_ms) {
    service.apply_workout_server_time(clock.get_unix_ms() + off_ms - round_trip_ms / 2, round_trip_ms);
  }
};

}  // namespace

TEST_CASE("clock: the server's best sample sets a clock 120 ms off") {
  ExactRig rig;
  const int64_t base = rig.clock.get_unix_ms();
  rig.sample(180, 200);  // a slow reply's estimate: 180 ms off, stepped (the best so far)
  REQUIRE(rig.system_time.set_unix_ms_calls == std::vector<int64_t>{base + 180});
  rig.clock.advance_ms(2'000);
  rig.sample(120 - 180, 40);  // the server is 120 ms ahead of the first clock: 60 ms off the stepped one
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.system_time.set_unix_ms_calls[1] == base + 2'000 + 120);
  rig.clock.advance_ms(3'000);
  rig.sample(-50, 150);  // 50 ms off alone, but the 40 ms sample carried by uptime is the best: left alone
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
  CHECK(rig.clock.get_unix_ms() == base + 5'000 + 120);
}

TEST_CASE("clock: a clock 40 ms off the best sample is left alone") {
  ExactRig rig;
  rig.sample(40, 20);
  rig.sample(-40, 20);
  rig.sample(49, 10);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  CHECK(rig.set_by == std::vector<ClockSetBy>{ClockSetBy::workout_server});  // the first confirms it
  rig.sample(50, 5);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("clock: only slow server samples set nothing") {
  ExactRig rig;
  for (const int64_t round_trip_ms : {301, 400, 2'000, 350, 301, 900}) rig.sample(2'000, round_trip_ms);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  CHECK(rig.set_by.empty());
  // An unknown clock is not set by them either: SNTP or a faster reply sets it.
  Rig unknown;
  unknown.service.start();
  unknown.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000, 301);
  CHECK_FALSE(unknown.service.is_known());
  unknown.service.apply_workout_server_time(utc(2026, 12, 5, 16, 0) * 1000, 300);
  CHECK(unknown.service.is_known());
}

TEST_CASE("clock: the best of the last five, not of all") {
  ExactRig rig;
  rig.sample(0, 10);  // the best, until five newer ones push it out
  for (int i = 0; i < 4; ++i) {
    rig.clock.advance_ms(1'000);
    rig.sample(200, 100);
  }
  CHECK(rig.system_time.set_unix_ms_calls.empty());  // the 10 ms one still holds
  rig.clock.advance_ms(1'000);
  rig.sample(200, 100);  // the fifth newer one: the 10 ms sample is out, the newest of the ties is the best
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);
  // A new server database clears them: the next sample is judged alone.
  rig.service.require_server_proof(false);
}

TEST_CASE("clock: SNTP and the date header still move the clock only when 1 s off") {
  ExactRig rig;
  rig.service.set_link_up(true);
  const int64_t read = rig.clock.get_unix_ms();
  rig.sync_sntp(read + 999);
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  rig.sync_sntp(read + 1'000);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("clock: a new server database clears the samples") {
  ExactRig rig;
  rig.service.set_link_up(true);
  rig.sample(0, 10);
  rig.service.require_server_proof(true);  // waits for SNTP to agree
  rig.sync_sntp(rig.clock.get_unix_ms());  // agrees on the next sample
  rig.clock.advance_ms(1'000);
  rig.sample(200, 100);  // judged without the old database's 10 ms sample
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

// Security review: the SNTP bound holds for the sample that is offered, not only for the newest one.
TEST_CASE("clock: a bad fast sample from before SNTP is not chosen after SNTP answers") {
  ExactRig rig;
  rig.service.set_link_up(true);
  const int64_t truth = rig.clock.get_unix_ms();
  rig.sample(10 * 60'000, 10);  // 10 min off, fast: no SNTP yet to bound it, so it sets the clock
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);
  rig.sync_sntp(truth);  // SNTP far off the server-set clock: wins, the server's samples are gone
  REQUIRE(rig.clock.get_unix_ms() == truth);
  rig.clock.advance_ms(1'000);
  rig.sample(200, 100);  // a good, slower sample
  CHECK(rig.clock.get_unix_ms() == truth + 1'000 + 200);
}

TEST_CASE("clock: a stored sample over 5 min off a recent SNTP answer is dropped before the best is chosen") {
  ExactRig rig;
  rig.service.set_link_up(true);
  const int64_t truth = rig.clock.get_unix_ms();
  rig.sample(0, 10);           // the best
  rig.sample(10 * 60'000, 20);  // 10 min off, the second best: kept, not chosen, no SNTP yet to bound it
  CHECK(rig.system_time.set_unix_ms_calls.empty());
  rig.sync_sntp(truth);  // agrees with the clock
  for (int i = 0; i < 5; ++i) {  // the 10 min sample is dropped at once; the 10 ms one goes out with the fifth
    rig.clock.advance_ms(1'000);
    rig.sample(200, 100);
  }
  // Never set from the 10 min sample: from the good ones only.
  for (const int64_t set : rig.system_time.set_unix_ms_calls) CHECK(std::llabs(set - rig.clock.get_unix_ms()) < 60'000);
  CHECK(rig.clock.get_unix_ms() == truth + 5'000 + 200);
}

TEST_CASE("clock: pairing again drops the old server's samples") {
  ExactRig rig;
  rig.sample(0, 10);
  rig.service.require_server_proof(false);  // the owner paired (again)
  rig.clock.advance_ms(1'000);
  rig.sample(200, 100);  // judged alone
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);
}

TEST_CASE("clock: a server sample handed on 80 ms after it arrived sets the same clock as one handed on at once") {
  ExactRig rig;
  const int64_t arrived_uptime = rig.clock.get_uptime_ms();
  const int64_t read_at_arrival = rig.clock.get_unix_ms();
  // The server is 100 ms ahead; its reply (a 20 ms round trip) is read on the main loop 80 ms later.
  const int64_t server_ms = read_at_arrival + 100 - 10;
  rig.clock.advance_ms(80);
  rig.service.apply_workout_server_time(server_ms, 20, arrived_uptime);
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);
  CHECK(rig.system_time.set_unix_ms_calls[0] == read_at_arrival + 80 + 100);
}
