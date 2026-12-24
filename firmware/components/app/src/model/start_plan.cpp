#include "app/model/start_plan.h"

#include <algorithm>

namespace app {

StartPlan make_start_plan(const StartInput& input) {
  if (input.is_safe_start) {
    return {.is_stores_read_only = true, .opens_safe_start = true, .opens_setup = false, .retry_after_ms = kSafeStartRetryMs};
  }
  return {.is_stores_read_only = false, .opens_safe_start = false, .opens_setup = !input.has_setup, .retry_after_ms = 0};
}

namespace {

constexpr int32_t kCrashCountMax = 1000;  // noise that passed the marker check stays a small number

}  // namespace

int32_t next_crash_count(int32_t previous, ResetKind reason, bool has_marker) {
  switch (reason) {
    case ResetKind::panic:
    case ResetKind::watchdog:
    case ResetKind::brownout: {
      const int32_t before = has_marker ? std::clamp(previous, int32_t{0}, kCrashCountMax) : 0;
      return std::min(before + 1, kCrashCountMax);
    }
    case ResetKind::power_on:
    case ResetKind::software:
    case ResetKind::other: return 0;
  }
  return 0;
}

CrashStartMode get_crash_start_mode(int32_t crashes_in_a_row, bool was_display_started) {
  if (crashes_in_a_row < kSafeStartCrashCount) return CrashStartMode::normal;
  return was_display_started ? CrashStartMode::safe : CrashStartMode::wait;
}

bool should_start_wifi(StartMode mode) { return mode == StartMode::normal; }

bool marks_display_started(CrashStartMode mode) { return mode == CrashStartMode::normal; }

}  // namespace app
