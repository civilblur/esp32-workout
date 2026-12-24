#include "journal/model/record_time.h"

#include <algorithm>

namespace journal {

RecordTime make_record_time(bool is_clock_known, int64_t wall_unix_ms, int64_t uptime_ms, int64_t floor_unix_ms) {
  if (is_clock_known) return {wall_unix_ms, false};
  return {std::max(floor_unix_ms, kBuildFloorUnixMs) + uptime_ms, true};
}

}  // namespace journal
