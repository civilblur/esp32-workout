#pragma once
// The event log (GLOSSARY "Event log"): records wait in RAM and go to the `log` partition's ring of sectors in one
// batch, at most every 5 min (tick), and at once at a start, a restart or a crash (flush). Flash wear: about 1 KB an
// hour fills the 1 MB ring in about 40 days, so each sector is erased about 9 times a year.
//
// At open() the head (the sector written last) is the valid sector with the highest sequence; appending goes on after
// its last whole record, or in the next sector when its records end in a torn one. Reading goes round the ring from
// the sector after the head, oldest first. A full ring erases its oldest sector for the next one.
//
// Forced writes (a start, a crash, a restart) are limited by a WriteBudget the device keeps across restarts, so a crash
// or restart loop never turns the ring over: at most kForcedFlushesPerHourMax, and the full crash tail for at most
// kCrashTailsPerHourMax crashes, per hour of running time (the budget's own count, summed over the runs: a loop of
// short runs stays in one window; the first crash after an hour of running always gets its tail). Past that, a start's
// records wait for the 5-minute batch (lost if the board crashes first) and a crash keeps only its short summary; the
// suppressed ones are counted and written once, as one "skipped" record, in the next batch that reaches flash.
//
// Counted, not recorded one by one: fetch failures (one record an hour with the count per cause) and anything past
// kEventsPerHourMax records an hour (one "skipped" record says how many). Pure; single-threaded (the device's
// adapter calls it under its lock). Its memory is `work` (kLogbookWorkBytes), given once: it allocates nothing.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "logbook/model/log_record.h"
#include "logbook/port/event_log.h"
#include "logbook/port/log_flash.h"
#include "shared/model/error.h"
#include "shared/model/link_state.h"
#include "shared/port/clock.h"

namespace logbook {

inline constexpr int64_t kFlushPeriodMs = 5 * 60 * 1000;
inline constexpr int64_t kSummaryPeriodMs = 60 * 60 * 1000;
inline constexpr int64_t kDailyPeriodMs = 24 * kSummaryPeriodMs;
inline constexpr size_t kPendingMaxBytes = 12 * 1024;  // a crash tail (8 KB of text) with its records fits
inline constexpr size_t kLogbookWorkBytes = kPendingMaxBytes + kSectorBytes;
inline constexpr int32_t kEventsPerHourMax = 40;  // Wi-Fi, clock, setting and restart records
inline constexpr int64_t kPlausibleUnixS = 1735689600;  // 2025-01-01: an earlier clock was never set
inline constexpr int32_t kBudgetWindowS = 60 * 60;  // of running time
inline constexpr int32_t kForcedFlushesPerHourMax = 4;
inline constexpr int32_t kCrashTailsPerHourMax = 2;
inline constexpr int32_t kBudgetCountMax = 1'000'000;  // a count past it is noise

// The forced writes of the current window, across restarts (the device: RTC memory, which a crash or a restart keeps
// and a power cut clears). No clock: no clock the device has runs on through every reset (the RTC time's own retained
// state can start over at a reset), so the window is the running time the logbook itself adds up, run after run.
struct WriteBudget {
  int32_t window_up_s = 0;      // running time counted in the window
  int32_t starts = 0;           // starts in the window
  int32_t forced_flushes = 0;   // in the window
  int32_t crash_tails = 0;      // in the window
  int32_t skipped_flushes = 0;  // not yet in a "skipped" record
  int32_t skipped_tails = 0;    // not yet in a "skipped" record
};

// The budget as RTC memory keeps it: a plain block with no initializers. A global with a constructor (WriteBudget's
// `= 0`s) would be zeroed by C++ static initialization at every start, before app_main, noinit section or not (the
// board's crash test: the words read 0 after each panic while the marker and check held).
struct SavedWriteBudget {
  uint32_t marker;
  std::array<int32_t, 6> words;
  uint32_t check;  // CRC-32 of words
};
static_assert(std::is_trivially_default_constructible_v<SavedWriteBudget>,
              "kept in RTC noinit memory: nothing may run over it at a start");

// Writes the budget, the marker and the CRC.
void save_write_budget(const WriteBudget& budget, SavedWriteBudget& saved);
// The saved budget; nullopt for noise (after a power cut): a wrong marker, a wrong CRC or a count out of range.
std::optional<WriteBudget> read_write_budget(const SavedWriteBudget& saved);

// Every count from 0 to its maximum (RTC memory after a power cut holds noise; the device checks a marker and CRC too).
bool is_write_budget_valid(const WriteBudget& budget);
// Adds running time; at kBudgetWindowS a new window starts (forced writes, tails and starts from 0; the skipped
// counts stay until a record tells them).
void add_budget_running_time(WriteBudget& budget, int32_t seconds);
// Whether this crash gets its full crash tail: counted in the window, or counted as skipped.
bool take_crash_tail_budget(WriteBudget& budget);

struct BootFacts {
  std::string_view reset_reason;  // "power on", "panic", …
  std::string_view firmware;      // the app's version (git describe)
  std::optional<int32_t> crashes_in_a_row;
};

// The daily line's memory figures, from the device.
struct HealthReading {
  uint32_t internal_lowest_bytes = 0;
  uint32_t psram_lowest_bytes = 0;
};

class Logbook final : public EventLog {
 public:
  // work: at least kLogbookWorkBytes, kept for the logbook's life.
  Logbook(LogFlash& flash, const shared::Clock& clock, std::span<uint8_t> work);

  // Finds the head. input_invalid for a flash smaller than 2 sectors or not whole sectors; a read error as it came.
  // Records noted before or without it wait in RAM (and are dropped once that is full).
  shared::Result<void> open();

  void note_boot(const BootFacts& facts);
  void note_crash(std::string_view summary);
  void note_crash_line(uint32_t previous_uptime_s, std::string_view text);
  void note_restart(std::string_view reason);
  void note_link(shared::LinkState link) override;
  void note_fetch_failure(shared::Error error) override;
  void note_clock_set(std::string_view source) override;
  void note_setting(std::string_view name_space, std::string_view key, SettingChange change) override;
  // Any record; wifi, clock, setting and restart records count against kEventsPerHourMax.
  void note(LogKind kind, std::string_view text);

  // Every few seconds: the hour's counts, the daily line, and the batch when 5 min have passed since the last one.
  // The error of a failed write (the batch is dropped then).
  shared::Result<void> tick();
  // The waiting records to flash now. No write when nothing waits.
  shared::Result<void> flush();
  // The device's budget for forced writes (kept by the caller, across restarts), at a start: a noise budget starts
  // afresh, and this start counts. tick adds this run's running time to it. None: every forced write goes.
  void set_write_budget(WriteBudget* budget);
  // A start, a crash or a restart: flush() while the budget allows, else the records wait for tick (a skip counted).
  shared::Result<void> flush_forced();

  // The records in flash, oldest first (the text is valid during the call only).
  shared::Result<void> visit_records(const std::function<void(const LogRecord&)>& visit);
  // The records still waiting in RAM, oldest first.
  void visit_pending(const std::function<void(const LogRecord&)>& visit) const;

  std::function<HealthReading()> get_health;

 private:
  struct DayCounts {
    int32_t wifi_lost = 0;
    int32_t fetch_failures = 0;
    int32_t skipped = 0;
  };

  void add_record(LogKind kind, TimeBase base, uint32_t time_s, std::string_view text);
  void add_timed(LogKind kind, std::string_view text);
  void note_hour();
  void note_day(int64_t now_ms);
  shared::Result<void> scan_head();
  shared::Result<void> start_sector();
  size_t get_sector_offset(size_t sector) const { return sector * kSectorBytes; }

  LogFlash& flash_;
  const shared::Clock& clock_;
  std::span<uint8_t> pending_;
  std::span<uint8_t> scratch_;  // one sector: a batch's sector chunk, or a sector read
  size_t pending_bytes_ = 0;

  bool is_open_ = false;
  size_t sector_count_ = 0;
  std::optional<size_t> head_sector_;
  uint32_t head_sequence_ = 0;
  size_t write_offset_ = kSectorBytes;  // in the head sector; kSectorBytes: the next record starts a new sector

  int64_t last_flush_ms_ = 0;
  int64_t hour_start_ms_ = 0;
  int64_t day_start_ms_ = 0;
  int32_t events_this_hour_ = 0;
  int32_t skipped_count_ = 0;  // since the last "skipped" record
  std::array<int32_t, 16> fetch_failures_{};  // this hour, by shared::Error
  std::optional<shared::LinkState> reported_link_;  // up or lost: the last one recorded
  DayCounts day_;
  WriteBudget* budget_ = nullptr;
  int64_t budget_counted_ms_ = 0;  // this run's uptime already added to the budget
};

}  // namespace logbook
