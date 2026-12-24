#include "shared/model/backoff.h"

namespace shared {

uint32_t get_backoff_delay_ms(uint32_t attempt_count) {
  // 1000 << 5 already passes the cap; stopping there also keeps the shift in range.
  if (attempt_count >= 5) {
    return kBackoffCapMs;
  }
  const uint32_t delay_ms = kBackoffBaseMs << attempt_count;
  return delay_ms < kBackoffCapMs ? delay_ms : kBackoffCapMs;
}

}  // namespace shared
