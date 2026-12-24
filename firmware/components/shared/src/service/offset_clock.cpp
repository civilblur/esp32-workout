#include "shared/service/offset_clock.h"

namespace shared {

void OffsetClock::jump_to(int64_t target_unix_s) {
  offset_s_ = target_unix_s - inner_.get_unix_s();
  has_offset_ = true;
}

void OffsetClock::clear_offset() {
  offset_s_ = 0;
  has_offset_ = false;
}

}  // namespace shared
