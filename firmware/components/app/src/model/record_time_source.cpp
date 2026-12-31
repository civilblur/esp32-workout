#include "app/model/record_time_source.h"

#include <algorithm>
#include <memory>

#include "local_time/model/stockholm_time.h"

namespace app {

int64_t make_record_time_floor(int64_t newest_change_ms, std::optional<calendar::Date> last_date) {
  if (!last_date) return newest_change_ms;
  return std::max(newest_change_ms, local_time::from_stockholm(*last_date, 0, 0, 0) * 1000);
}

std::function<journal::RecordTime()> make_record_time_source(const local_time::ClockService& clock_service,
                                                             const shared::Clock& wall_clock,
                                                             const journal::JournalWriter& writer) {
  return [&clock_service, &wall_clock, &writer, floor = std::make_shared<std::optional<int64_t>>()] {
    if (!*floor) *floor = make_record_time_floor(writer.get_newest_change_ms(), clock_service.get_last_date());
    // To the ms where the clock reads them (L2 orders sets by the tap; the rest starts at it; the alarm and L7 read
    // the same "now"). A seconds-only clock gives the start of its second, as before.
    const int64_t wall_ms = wall_clock.has_unix_ms() ? wall_clock.get_unix_ms() : wall_clock.get_unix_s() * 1000;
    return journal::make_record_time(clock_service.is_known(), wall_ms, wall_clock.get_uptime_ms(), **floor);
  };
}

}  // namespace app
