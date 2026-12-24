#include "logbook/service/logbook.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <type_traits>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "fakes/fake_clock.h"
#include "fakes/fake_log_flash.h"
#include "fakes/memory_kv_store.h"
#include "logbook/model/log_record.h"
#include "logbook/service/logged_kv_store.h"
#include "network/service/network_store.h"

namespace {

using logbook::LogKind;
using logbook::LogRecord;

constexpr int64_t kDec7_2026 = 1796601600;  // 2026-12-07 00:00 UTC: a set clock

// One board: its log partition, its clock, and a logbook on them (a new Logbook on the same flash is a restart).
struct Board {
  explicit Board(size_t sector_count) : flash(sector_count) {}
  FakeLogFlash flash;
  FakeClock clock;
};

struct Run {
  explicit Run(Board& board) : work(logbook::kLogbookWorkBytes), book(board.flash, board.clock, work) {
    REQUIRE(book.open());
  }
  std::vector<uint8_t> work;
  logbook::Logbook book;
};

std::vector<std::string> read_texts(logbook::Logbook& book) {
  std::vector<std::string> texts;
  REQUIRE(book.visit_records([&](const LogRecord& record) { texts.emplace_back(record.text); }));
  return texts;
}

std::vector<LogRecord> read_kinds(logbook::Logbook& book, std::vector<std::string>& texts) {
  std::vector<LogRecord> records;
  REQUIRE(book.visit_records([&](const LogRecord& record) {
    texts.emplace_back(record.text);
    records.push_back(record);
  }));
  return records;
}

std::string make_text(int32_t number) {
  char text[32];
  std::snprintf(text, sizeof text, "record %06d", static_cast<int>(number));
  return text;
}

bool contains(const std::vector<uint8_t>& bytes, std::string_view text) {
  return std::search(bytes.begin(), bytes.end(), text.begin(), text.end()) != bytes.end();
}

}  // namespace

TEST_CASE("the ring wraps and finds its head after a restart") {
  Board board{8};  // 32 KB: a few hundred records go round it several times
  int32_t written = 0;
  {
    Run run{board};
    for (; written < 3000; ++written) {
      run.book.note_crash_line(static_cast<uint32_t>(written), make_text(written));  // not capped per hour
      if (written % 50 == 49) REQUIRE(run.book.flush());
    }
    REQUIRE(run.book.flush());
  }
  CHECK_FALSE(board.flash.has_overwrite());
  CHECK(board.flash.get_max_erase_count() > 1);  // it went round

  Run restarted{board};
  std::vector<std::string> texts = read_texts(restarted.book);
  // Oldest first, without a gap, ending with the newest; at least 6 of the 8 sectors' worth kept (one is being reused).
  REQUIRE(texts.size() > 6 * (logbook::kSectorBytes / (logbook::kRecordHeaderBytes + 13)));
  CHECK(texts.back() == make_text(written - 1));
  const int32_t first = written - static_cast<int32_t>(texts.size());
  for (size_t index = 0; index < texts.size(); ++index) {
    REQUIRE(texts[index] == make_text(first + static_cast<int32_t>(index)));
  }

  // The restarted run appends after the head, never over it.
  for (int32_t more = 0; more < 120; ++more, ++written) restarted.book.note_crash_line(0, make_text(written));
  REQUIRE(restarted.book.flush());
  texts = read_texts(restarted.book);
  CHECK(texts.back() == make_text(written - 1));
  const int32_t new_first = written - static_cast<int32_t>(texts.size());
  for (size_t index = 0; index < texts.size(); ++index) {
    REQUIRE(texts[index] == make_text(new_first + static_cast<int32_t>(index)));
  }
  CHECK_FALSE(board.flash.has_overwrite());
}

TEST_CASE("a torn record at power loss is skipped by its CRC") {
  // Torn inside the text, inside the length, right after the length, and inside the CRC.
  for (const size_t torn_at : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{9}, std::size_t{20}}) {
    CAPTURE(torn_at);
    Board board{8};
    {
      Run run{board};
      run.book.note(LogKind::setting, "set prefs/prefs");
      run.book.note(LogKind::setting, "set display/level");
      REQUIRE(run.book.flush());
      run.book.note(LogKind::wifi_lost, "wifi lost and this record is cut");
      run.book.note(LogKind::wifi_up, "wifi up");
      board.flash.tear_next_write_after(torn_at);
      CHECK_FALSE(run.book.flush());
    }
    Run restarted{board};
    CHECK(read_texts(restarted.book) == std::vector<std::string>{"set prefs/prefs", "set display/level"});
    restarted.book.note(LogKind::boot, "boot reset=power on");
    REQUIRE(restarted.book.flush());
    CHECK(read_texts(restarted.book) ==
          std::vector<std::string>{"set prefs/prefs", "set display/level", "boot reset=power on"});
    CHECK_FALSE(board.flash.has_overwrite());  // the next start went to a fresh sector, not over the torn bytes
  }
}

TEST_CASE("records are batched: one flash write per 5 minutes") {
  Board board{8};
  Run run{board};
  run.book.note(LogKind::setting, "set prefs/prefs");
  for (int32_t second = 10; second < 300; second += 10) {
    board.clock.advance_s(10);
    if (second % 60 == 0) run.book.note(LogKind::setting, "set display/level");
    REQUIRE(run.book.tick());
  }
  CHECK(board.flash.get_write_count() == 0);
  board.clock.advance_s(10);  // 5 min since the start
  REQUIRE(run.book.tick());
  CHECK(board.flash.get_write_count() == 1);
  CHECK(read_texts(run.book).size() == 5);

  // The next records wait for the next 5 minutes, however many there are.
  for (int32_t second = 0; second < 290; second += 10) {
    board.clock.advance_s(10);
    run.book.note(LogKind::clock_set, "clock set by sntp");
    REQUIRE(run.book.tick());
  }
  CHECK(board.flash.get_write_count() == 1);
  board.clock.advance_s(10);
  REQUIRE(run.book.tick());
  CHECK(board.flash.get_write_count() == 2);

  // Nothing waiting: no write at all.
  for (int32_t minute = 0; minute < 50; ++minute) {
    board.clock.advance_s(60);
    REQUIRE(run.book.tick());
  }
  CHECK(board.flash.get_write_count() == 2);

  // A restart or a crash writes at once.
  run.book.note(LogKind::restart, "restart");
  REQUIRE(run.book.flush());
  CHECK(board.flash.get_write_count() == 3);
}

TEST_CASE("a month of hourly records fits") {
  // About 1 KB an hour (the budget): ten records of about 100 bytes, written every 5 minutes. After 40 days every one
  // is still there, the first one first; no sector has been erased twice.
  Board board{256};  // the 1 MB log partition
  board.clock.unix_s = kDec7_2026;
  Run run{board};
  constexpr int32_t kDays = 40;
  constexpr int32_t kPerHour = 10;
  const std::string padding(76, '.');
  for (int32_t hour = 0; hour < kDays * 24; ++hour) {
    for (int32_t index = 0; index < kPerHour; ++index) {
      run.book.note(LogKind::setting, make_text(hour * kPerHour + index) + padding);
      board.clock.advance_s(360);
      REQUIRE(run.book.tick());
    }
  }
  REQUIRE(run.book.flush());
  std::vector<std::string> texts;
  const std::vector<LogRecord> records = read_kinds(run.book, texts);
  std::vector<std::string> settings;
  for (size_t index = 0; index < records.size(); ++index) {
    if (records[index].kind == LogKind::setting) settings.push_back(texts[index]);
  }
  REQUIRE(settings.size() == static_cast<size_t>(kDays * 24 * kPerHour));
  CHECK(settings.front() == make_text(0) + padding);
  CHECK(settings.back() == make_text(kDays * 24 * kPerHour - 1) + padding);
  CHECK(records.front().time_base == logbook::TimeBase::unix);
  CHECK(records.front().time_s == kDec7_2026);
  CHECK(board.flash.get_max_erase_count() == 1);
}

TEST_CASE("the Wi-Fi password never reaches a record") {
  Board board{8};
  Run run{board};
  MemoryKvStore network_kv;
  logbook::LoggedKvStore logged{network_kv, run.book, "network"};
  network::NetworkStore store{logged};
  network::SavedNetworks saved;
  saved.push_back({.ssid = "Hemma-5G", .password = "correct-horse-battery"});
  REQUIRE(store.write_networks(saved));
  REQUIRE(logged.erase_key("wifi"));
  REQUIRE(run.book.flush());

  CHECK(read_texts(run.book) == std::vector<std::string>{"set network/wifi", "erase network/wifi"});
  CHECK_FALSE(contains(board.flash.get_bytes(), "correct-horse-battery"));
  CHECK_FALSE(contains(board.flash.get_bytes(), "Hemma-5G"));
  CHECK(network_kv.get_write_count() == 1);  // the store got the value; only the record went without it
}

TEST_CASE("an hour's fetch failures are one record with the count, not one each") {
  Board board{8};
  Run run{board};
  for (int32_t index = 0; index < 30; ++index) run.book.note_fetch_failure(shared::Error::network_unreachable);
  for (int32_t index = 0; index < 2; ++index) run.book.note_fetch_failure(shared::Error::remote_rejected);
  board.clock.advance_s(3600);
  REQUIRE(run.book.tick());
  REQUIRE(run.book.flush());
  std::vector<std::string> texts;
  const std::vector<LogRecord> records = read_kinds(run.book, texts);
  REQUIRE(records.size() == 1);
  CHECK(records[0].kind == LogKind::fetch_failures);
  CHECK(texts[0] == "fetch failures 32: network_unreachable 30, remote_rejected 2");
}

TEST_CASE("Wi-Fi lost and back are noted once per change, and a flapping link is capped") {
  Board board{8};
  Run run{board};
  run.book.note_link(shared::LinkState::joining);
  run.book.note_link(shared::LinkState::up);
  run.book.note_link(shared::LinkState::up);
  run.book.note_link(shared::LinkState::joining);  // a short drop NetworkService still handles: nothing
  run.book.note_link(shared::LinkState::up);
  run.book.note_link(shared::LinkState::lost);
  run.book.note_link(shared::LinkState::lost);
  run.book.note_link(shared::LinkState::up);
  REQUIRE(run.book.flush());
  CHECK(read_texts(run.book) == std::vector<std::string>{"wifi up", "wifi lost", "wifi up"});

  for (int32_t index = 0; index < 100; ++index) {
    run.book.note_link(index % 2 == 0 ? shared::LinkState::lost : shared::LinkState::up);
  }
  board.clock.advance_s(3600);
  REQUIRE(run.book.tick());
  REQUIRE(run.book.flush());
  const std::vector<std::string> texts = read_texts(run.book);
  CHECK(texts.size() == static_cast<size_t>(logbook::kEventsPerHourMax) + 1);
  CHECK(texts.back() == "skipped 63 records (over 40 an hour or the buffer full)");
}

TEST_CASE("no wifi lost at the start before any link was up, nor an erase of a namespace that holds nothing") {
  Board board{8};
  Run run{board};
  run.book.note_link(shared::LinkState::lost);  // the first run: no saved network yet
  run.book.note_link(shared::LinkState::joining);
  run.book.note_link(shared::LinkState::lost);  // the first join failed
  MemoryKvStore commute_kv;
  logbook::LoggedKvStore logged{commute_kv, run.book, "commute"};
  REQUIRE(logged.erase_all_keys());  // setup's first-run erase on an empty store: nothing to say
  REQUIRE(logged.write_string("c0", "{}"));
  REQUIRE(logged.erase_all_keys());
  run.book.note_link(shared::LinkState::up);
  run.book.note_link(shared::LinkState::lost);
  REQUIRE(run.book.flush());
  CHECK(read_texts(run.book) == std::vector<std::string>{"set commute/c0", "erase commute/*", "wifi up", "wifi lost"});
}

TEST_CASE("boot, crash and its tail, clock, daily: the texts the dump shows") {
  Board board{8};
  Run run{board};
  run.book.note_boot({.reset_reason = "panic", .firmware = "343804a", .crashes_in_a_row = 2});
  run.book.note_crash("task=main pc=0x42001234 bt=0x42001234 0x42005678");
  run.book.note_crash_line(61, "E app: something failed");
  run.book.note_clock_set("sntp");
  run.book.get_health = [] { return logbook::HealthReading{.internal_lowest_bytes = 61234, .psram_lowest_bytes = 5123456}; };
  run.book.note_link(shared::LinkState::up);
  run.book.note_link(shared::LinkState::lost);
  run.book.note_fetch_failure(shared::Error::network_unreachable);
  board.clock.advance_s(24 * 3600);
  REQUIRE(run.book.tick());
  REQUIRE(run.book.flush());
  std::vector<std::string> texts;
  const std::vector<LogRecord> records = read_kinds(run.book, texts);
  REQUIRE(records.size() == 8);
  CHECK(texts[0] == "boot reset=panic fw=343804a crashes=2");
  CHECK(texts[1] == "task=main pc=0x42001234 bt=0x42001234 0x42005678");
  CHECK(records[2].kind == LogKind::crash_line);
  CHECK(records[2].time_base == logbook::TimeBase::previous_run);
  CHECK(records[2].time_s == 61);
  CHECK(texts[3] == "clock set by sntp");
  CHECK(texts[4] == "wifi up");
  CHECK(texts[5] == "wifi lost");
  CHECK(texts[6] == "fetch failures 1: network_unreachable 1");
  CHECK(records[7].kind == LogKind::daily);
  CHECK(texts[7] == "daily up 1d 0h, wifi lost 1, fetch failures 1, skipped 0, internal lowest 61234 B, PSRAM lowest 5123456 B");
  CHECK(records[0].time_base == logbook::TimeBase::uptime);
}

TEST_CASE("a fresh or foreign partition reads empty and takes records") {
  Board board{4};
  std::vector<uint8_t> foreign(logbook::kSectorBytes * 4, 0x5A);
  REQUIRE(board.flash.erase_sector(0));
  REQUIRE(board.flash.write(0, foreign));  // not a logbook: no valid sector header anywhere
  Run run{board};
  CHECK(read_texts(run.book).empty());
  run.book.note(LogKind::boot, "boot reset=power on");
  REQUIRE(run.book.flush());
  CHECK(read_texts(run.book) == std::vector<std::string>{"boot reset=power on"});
}

// Writes a small partition image for tools/log_dump.py's own check (tests/tools/log_dump_test.py, run after the host
// tests by tools/test-host.sh): the bytes the device writes, decoded by the script that reads the board.
TEST_CASE("the dump image: what tools/log_dump.py decodes") {
  Board board{4};
  board.clock.uptime_ms = 5000;
  {
    Run run{board};
    run.book.note_boot({.reset_reason = "power on", .firmware = "343804a", .crashes_in_a_row = std::nullopt});
    run.book.note_crash_line(42, "I wifi: connected to Skarpnäck");
    board.clock.unix_s = kDec7_2026 + 7 * 3600 + 30 * 60;
    run.book.note_clock_set("date header");
    REQUIRE(run.book.flush());
    for (int32_t index = 0; index < 200; ++index) run.book.note_crash_line(60, make_text(index));  // on into the second sector
    REQUIRE(run.book.flush());
    run.book.note(LogKind::wifi_lost, "wifi lost and this record is cut");
    board.flash.tear_next_write_after(15);
    CHECK_FALSE(run.book.flush());
  }
  std::ofstream image(LOGBOOK_DUMP_IMAGE_PATH, std::ios::binary);
  REQUIRE(image);
  image.write(reinterpret_cast<const char*>(board.flash.get_bytes().data()),
              static_cast<std::streamsize>(board.flash.get_bytes().size()));
  CHECK(image.good());
}

// One start of a crash loop on `board`: the boot, the crash and (budget allowing) its tail, a forced write, then
// `run_s` seconds of running with a tick every 10 s before the next crash. Every start's uptime begins at 0 and there
// is no wall clock: only the budget carries time from start to start.
void run_crash_start(Board& board, logbook::WriteBudget& budget, int32_t crash, int32_t run_s) {
  board.clock.unix_s = 0;
  board.clock.uptime_ms = 0;
  Run run{board};
  run.book.set_write_budget(&budget);
  run.book.note_boot({.reset_reason = "panic", .firmware = "343804a", .crashes_in_a_row = crash + 1});
  run.book.note_crash("panic: crash " + std::to_string(crash));
  if (logbook::take_crash_tail_budget(budget)) {
    const std::string padding(90, '.');
    for (int32_t line = 0; line < 80; ++line) {
      run.book.note_crash_line(9, "E crash " + std::to_string(crash) + " line " + std::to_string(line) + padding);
    }
  }
  REQUIRE(run.book.flush_forced());
  for (int32_t second = 0; second < run_s; second += 10) {
    board.clock.advance_s(10);
    REQUIRE(run.book.tick());
  }
}

TEST_CASE("a loop of 200 crashes keeps the first crash's tail and the history before it") {
  Board board{256};
  board.clock.unix_s = kDec7_2026;
  {  // three weeks of history
    Run run{board};
    for (int32_t index = 0; index < 21 * 24 * 2; ++index) {
      run.book.note(LogKind::setting, "history " + make_text(index));
      board.clock.advance_s(1800);
      REQUIRE(run.book.tick());
    }
    REQUIRE(run.book.flush());
  }
  const size_t writes_before = board.flash.get_write_count();

  // A panic every 10 s: the next crash comes before any 5-minute batch.
  logbook::WriteBudget budget;
  for (int32_t crash = 0; crash < 200; ++crash) run_crash_start(board, budget, crash, 10);
  // Four forced writes in the window (2000 s of running), each at most three sector chunks (a tail is about 8 KB).
  CHECK(board.flash.get_write_count() - writes_before <= static_cast<size_t>(3 * logbook::kForcedFlushesPerHourMax));
  CHECK(budget.starts == 200);
  CHECK(budget.window_up_s == 2000);

  // The board is fixed: its start is still over the limit, so its records go with the first 5-minute batch, which also
  // tells the suppressed count once.
  board.clock.uptime_ms = 0;
  Run fixed{board};
  fixed.book.set_write_budget(&budget);
  fixed.book.note_boot({.reset_reason = "power on", .firmware = "4d31c04", .crashes_in_a_row = 0});
  REQUIRE(fixed.book.flush_forced());
  for (int32_t second = 0; second < 300; second += 10) {
    board.clock.advance_s(10);
    REQUIRE(fixed.book.tick());
  }

  const std::vector<std::string> texts = read_texts(fixed.book);
  CHECK(texts.front() == "history " + make_text(0));
  const auto count_starting = [&texts](std::string_view prefix) {
    return std::ranges::count_if(texts, [prefix](const std::string& text) { return text.starts_with(prefix); });
  };
  CHECK(count_starting("E crash 0 line ") == 80);
  CHECK(count_starting("E crash 1 line ") == 80);
  CHECK(count_starting("E crash 2 line ") == 0);
  CHECK(count_starting("panic: crash ") == logbook::kForcedFlushesPerHourMax);
  CHECK(texts.back() == "skipped at starts: 196 crash tails, 197 forced writes (over 2 and 4 an hour)");
  CHECK(texts[texts.size() - 2] == "boot reset=power on fw=4d31c04 crashes=0");
  CHECK(count_starting("skipped at starts: ") == 3);  // crash 2's and 3's skipped tails went in their own writes
}

// Task 22's crash test on the board: every start got a full tail, because the window's clock (the RTC time) started
// over at a reset and read as noise. The budget now keeps its own running time; a start never resets it.
TEST_CASE("crash starts with no clock running on keep one budget: 8 crashes in 25 minutes, 2 tails") {
  Board board{256};
  logbook::WriteBudget budget;
  for (int32_t crash = 0; crash < 8; ++crash) run_crash_start(board, budget, crash, 180);
  CHECK(budget.crash_tails == 2);
  CHECK(budget.skipped_tails == 6 - 2);  // crash 2's and 3's went in their forced writes' skipped records
  CHECK(budget.forced_flushes == 4);
  CHECK(budget.starts == 8);
  std::vector<std::string> texts;
  Run reader{board};
  texts = read_texts(reader.book);
  CHECK(std::ranges::count_if(texts, [](const std::string& text) { return text.starts_with("E crash ") && text.find(" line 0.") != std::string::npos; }) == 2);
}

TEST_CASE("the write budget: a new window after an hour of running in total, and noise starts afresh") {
  Board board{8};
  logbook::WriteBudget budget;
  // Seven starts of 10 minutes each: the window rolls at the sixth start's end (an hour of running).
  for (int32_t start = 0; start < 6; ++start) run_crash_start(board, budget, start, 600);
  CHECK(budget.window_up_s == 0);
  CHECK(budget.forced_flushes == 0);
  CHECK(budget.crash_tails == 0);
  CHECK(budget.skipped_flushes + budget.skipped_tails == 0);  // told in the batches of the 10-minute runs
  run_crash_start(board, budget, 6, 0);
  CHECK(budget.crash_tails == 1);  // the first crash of the new window gets its tail
  CHECK(budget.forced_flushes == 1);

  logbook::WriteBudget noise{.window_up_s = 99999, .starts = -3, .forced_flushes = 7};
  CHECK_FALSE(logbook::is_write_budget_valid(noise));
  Run run{board};
  run.book.set_write_budget(&noise);
  CHECK(noise.forced_flushes == 0);
  CHECK(noise.starts == 1);
  CHECK(logbook::is_write_budget_valid(logbook::WriteBudget{}));
}

// The board's crash test of 9d15405: the budget's words read 0 after every panic while the marker and check held,
// because WriteBudget's `= 0` initializers gave the RTC noinit global a constructor. RTC memory holds the plain block.
static_assert(std::is_trivially_default_constructible_v<logbook::SavedWriteBudget>);
static_assert(!std::is_trivially_default_constructible_v<logbook::WriteBudget>);  // why it may never sit there itself

TEST_CASE("a saved write budget reads back the same") {
  const logbook::WriteBudget budget{.window_up_s = 1234, .starts = 7, .forced_flushes = 4, .crash_tails = 2,
                                    .skipped_flushes = 3, .skipped_tails = 5};
  logbook::SavedWriteBudget saved;  // as RTC memory holds it: whatever was there
  std::memset(&saved, 0xA5, sizeof saved);
  logbook::save_write_budget(budget, saved);
  const std::optional<logbook::WriteBudget> read = logbook::read_write_budget(saved);
  REQUIRE(read);
  CHECK(read->window_up_s == 1234);
  CHECK(read->starts == 7);
  CHECK(read->forced_flushes == 4);
  CHECK(read->crash_tails == 2);
  CHECK(read->skipped_flushes == 3);
  CHECK(read->skipped_tails == 5);
}

TEST_CASE("a saved write budget with a wrong marker, CRC or count reads as none") {
  const logbook::WriteBudget budget{.window_up_s = 60, .starts = 2, .forced_flushes = 2, .crash_tails = 1};
  logbook::SavedWriteBudget saved{};
  logbook::save_write_budget(budget, saved);
  logbook::SavedWriteBudget wrong_marker = saved;
  wrong_marker.marker ^= 1;
  CHECK_FALSE(logbook::read_write_budget(wrong_marker));
  logbook::SavedWriteBudget zeroed_words = saved;  // what the constructor did on the board
  zeroed_words.words.fill(0);
  CHECK_FALSE(logbook::read_write_budget(zeroed_words));
  logbook::SavedWriteBudget out_of_range{};
  logbook::save_write_budget({.window_up_s = 99999}, out_of_range);  // a CRC that fits noise
  CHECK_FALSE(logbook::read_write_budget(out_of_range));
  logbook::SavedWriteBudget noise;
  std::memset(&noise, 0x5A, sizeof noise);
  CHECK_FALSE(logbook::read_write_budget(noise));
}

TEST_CASE("crash starts through RTC memory keep one budget: 4 crashes, 2 tails, then the skipped record") {
  // Each start reads the budget from the saved block and writes it back, as the device does.
  Board board{64};
  logbook::SavedWriteBudget rtc;
  std::memset(&rtc, 0, sizeof rtc);  // a power cut: noise, here zeros
  for (int32_t crash = 0; crash < 4; ++crash) {
    logbook::WriteBudget budget = logbook::read_write_budget(rtc).value_or(logbook::WriteBudget{});
    run_crash_start(board, budget, crash, 0);
    logbook::save_write_budget(budget, rtc);
  }
  const std::optional<logbook::WriteBudget> kept = logbook::read_write_budget(rtc);
  REQUIRE(kept);
  CHECK(kept->starts == 4);
  CHECK(kept->crash_tails == 2);
  CHECK(kept->forced_flushes == 4);
  Run reader{board};
  const std::vector<std::string> texts = read_texts(reader.book);
  CHECK(std::ranges::count_if(texts, [](const std::string& text) { return text.starts_with("skipped at starts: "); }) == 2);
}
