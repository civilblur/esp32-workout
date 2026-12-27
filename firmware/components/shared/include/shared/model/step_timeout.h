#pragma once

// A request with a deadline as a whole takes it step by step: what one step (connect, write, read) may wait. Pure.

#include <algorithm>
#include <cstdint>

namespace shared {

// The time left until `deadline_ms`, at most `max_step_ms`; 0 once the deadline has passed.
inline int get_step_timeout_ms(int64_t now_ms, int64_t deadline_ms, int64_t max_step_ms) {
  return static_cast<int>(std::clamp<int64_t>(deadline_ms - now_ms, 0, max_step_ms));
}

}  // namespace shared
