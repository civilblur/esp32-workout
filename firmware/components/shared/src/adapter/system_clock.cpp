#include "shared/adapter/system_clock.h"

#include <ctime>

#include "esp_timer.h"

namespace shared {

int64_t SystemClock::get_unix_s() const { return static_cast<int64_t>(std::time(nullptr)); }

int64_t SystemClock::get_uptime_ms() const { return esp_timer_get_time() / 1000; }

}  // namespace shared
