// Copied from esp32-music-display components/screen_schedule/src/model/screen_timeout.cpp at 63816ace; changed:
// namespace display; texts and the toggle out; step_timeout_s and can_step_timeout are new.
#include "display/model/screen_timeout.h"

#include <algorithm>

#include "display/model/option_step.h"

namespace display {

int32_t make_timeout_s(int32_t stored_s) {
  const bool is_known = std::ranges::find(kScreenTimeoutOptions, stored_s) != kScreenTimeoutOptions.end();
  return is_known ? stored_s : 0;
}

bool is_screen_idle(int32_t timeout_s, int64_t touch_idle_ms) {
  return timeout_s > 0 && touch_idle_ms >= int64_t{timeout_s} * 1000;
}

int32_t step_timeout_s(int32_t timeout_s, int32_t delta) {
  return step_option(kScreenTimeoutOptions, make_timeout_s(timeout_s), delta, 0);
}

bool can_step_timeout(int32_t timeout_s, int32_t delta) {
  return step_timeout_s(timeout_s, delta) != make_timeout_s(timeout_s);
}

}  // namespace display
