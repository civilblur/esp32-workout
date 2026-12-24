#include <doctest/doctest.h>

#include "app/model/start_plan.h"

TEST_CASE("safe start: every store read-only, the safe-start screen, retry after 30 min") {
  auto p = app::make_start_plan({true, true});
  CHECK(p.is_stores_read_only);
  CHECK(p.opens_safe_start);
  CHECK(p.retry_after_ms == 30 * 60 * 1000);
}

TEST_CASE("a normal start without setup opens setup, stores writable") {
  auto p = app::make_start_plan({false, false});
  CHECK_FALSE(p.is_stores_read_only);
  CHECK(p.opens_setup);
  CHECK_FALSE(p.opens_safe_start);
}

TEST_CASE("a normal start after setup opens the start tab") {
  auto p = app::make_start_plan({false, true});
  CHECK_FALSE(p.opens_setup);
  CHECK_FALSE(p.opens_safe_start);
  CHECK(p.retry_after_ms == 0);
}

TEST_CASE("panic, watchdog and brownout count; power on and software reset it; noise without the marker reads 0") {
  using app::ResetKind;
  CHECK(app::next_crash_count(0, ResetKind::panic, true) == 1);
  CHECK(app::next_crash_count(1, ResetKind::watchdog, true) == 2);
  CHECK(app::next_crash_count(2, ResetKind::brownout, true) == 3);
  CHECK(app::next_crash_count(5, ResetKind::power_on, true) == 0);
  CHECK(app::next_crash_count(5, ResetKind::software, true) == 0);
  CHECK(app::next_crash_count(5, ResetKind::other, true) == 0);
  // RTC memory at power on: whatever it holds, without the marker the count starts from 0.
  CHECK(app::next_crash_count(123456789, ResetKind::panic, false) == 1);
  CHECK(app::next_crash_count(-7, ResetKind::panic, false) == 1);
  CHECK(app::next_crash_count(-7, ResetKind::power_on, false) == 0);
  // Noise that passed the marker stays small and never overflows.
  CHECK(app::next_crash_count(-7, ResetKind::panic, true) == 1);
  CHECK(app::next_crash_count(INT32_MAX, ResetKind::panic, true) == 1000);
}

TEST_CASE("3 crashes in a row: the safe start after the display started, else wait") {
  CHECK(app::get_crash_start_mode(0, false) == app::CrashStartMode::normal);
  CHECK(app::get_crash_start_mode(2, true) == app::CrashStartMode::normal);
  CHECK(app::get_crash_start_mode(3, true) == app::CrashStartMode::safe);
  CHECK(app::get_crash_start_mode(3, false) == app::CrashStartMode::wait);
  CHECK(app::get_crash_start_mode(9, true) == app::CrashStartMode::safe);
}

TEST_CASE("a crash during a safe start after the display came up leads to the wait, never another safe start") {
  using app::CrashStartMode;
  using app::ResetKind;
  // Three crashes after the display started: the safe start, which marks nothing.
  int32_t count = 0;
  bool was_display_started = false;
  for (int i = 0; i < 3; ++i) {
    count = app::next_crash_count(count, ResetKind::panic, true);
    const CrashStartMode mode = app::get_crash_start_mode(count, was_display_started);
    was_display_started = app::marks_display_started(mode);  // as the board's marker: set once the display runs
    if (i < 2) CHECK(mode == CrashStartMode::normal);
    if (i == 2) CHECK(mode == CrashStartMode::safe);
  }
  CHECK_FALSE(was_display_started);
  // The safe start's display came up, then it crashed: the next start waits 30 min.
  count = app::next_crash_count(count, ResetKind::panic, true);
  CHECK(count == 4);
  CHECK(app::get_crash_start_mode(count, was_display_started) == CrashStartMode::wait);
  CHECK_FALSE(app::marks_display_started(CrashStartMode::wait));
  // The wait ends in a software restart: a normal start.
  count = app::next_crash_count(count, ResetKind::software, true);
  CHECK(app::get_crash_start_mode(count, false) == CrashStartMode::normal);
  CHECK(app::marks_display_started(CrashStartMode::normal));
}

TEST_CASE("Wi-Fi starts in a normal start only, never in the safe start") {
  CHECK_FALSE(app::should_start_wifi(app::StartMode::safe));
  CHECK(app::should_start_wifi(app::StartMode::normal));
}
