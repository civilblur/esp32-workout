// Copied from esp32-music-display components/screen_schedule/src/model/presence.cpp at 63816ace; changed: namespace
// display; is_presence_sensor waits for plan 6b.
#include "display/model/presence.h"

#include <algorithm>

namespace display {

Presence to_presence(std::string_view state) {
  if (state == "on") return Presence::occupied;
  if (state == "off") return Presence::vacant;
  return Presence::unknown;
}

std::string_view to_presence_text(Presence presence) {
  switch (presence) {
    case Presence::occupied:
      return "occupied";
    case Presence::vacant:
      return "vacant";
    case Presence::unknown:
      break;
  }
  return "unknown";
}

int64_t to_timeout_idle_ms(Presence presence, int64_t presence_ms, int64_t touch_idle_ms) {
  if (presence == Presence::occupied) return 0;
  return std::min(presence_ms, touch_idle_ms);
}

}  // namespace display
