#pragma once
// The crash count (GLOSSARY "Crash count"; design "Crashes and watchdogs"): how many starts in a row ended in a crash,
// kept in RTC memory with a marker (it survives a reset, not a power cut). The counting rule is the pure
// app::next_crash_count (app/model/start_plan.h). Device only.
#include <cstdint>

namespace board {

struct CrashStart {
  int32_t crashes_in_a_row;
  bool is_safe_start;  // 3 in a row, and the last start got as far as the display
};

// Counts this start: one more after a panic, a watchdog reset or a brownout, else 0. The first call counts; later
// calls return the same. First thing in app_main (its count goes into the event log's boot record).
CrashStart read_crash_start();

// 3 crashes in a row that came before the display started (a safe start would crash the same way): logs, waits 30 min,
// then restarts. Returns at once otherwise. Call after logbook::start_logbook (the boot record is written first) and
// before board::start_board.
void wait_after_crashes_before_display();

// board::start_board has returned: a crash from here on is one after the display started. A safe start marks nothing
// (app::marks_display_started), so a crash inside it leads to the wait, not to another safe start.
void note_display_started();

// A normal start that has run app::kCrashCountClearMs: the count goes back to 0 (logged once). Never in a safe start
// (only its restart clears it). Any task.
void clear_crash_count();

}  // namespace board
