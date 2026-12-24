#pragma once

#include <cstdint>

namespace shared {

inline constexpr uint32_t kBackoffBaseMs = 1'000;
inline constexpr uint32_t kBackoffCapMs = 30'000;

// Delay before retry number `attempt_count` (0-based): 1000 ms << attempt_count, capped at 30 s.
uint32_t get_backoff_delay_ms(uint32_t attempt_count);

}  // namespace shared
