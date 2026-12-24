#pragma once
// AppPorts::record_time, built the same way by the firmware and the simulator.
#include <cstdint>
#include <functional>
#include <optional>

#include "calendar/date.h"
#include "journal/model/record_time.h"
#include "journal/port/journal_writer.h"
#include "local_time/service/clock_service.h"
#include "shared/port/clock.h"

namespace app {

// The later of the journal's newest change time and the last known date at 00:00 Stockholm.
int64_t make_record_time_floor(int64_t newest_change_ms, std::optional<calendar::Date> last_date);

// journal::make_record_time on the clock service, the wall clock and the floor. The floor is computed at the first
// call (after ClockService::start has loaded the last date; the journal is open by then) and kept for the run, shared
// by every copy of the returned function. The arguments must outlive it.
std::function<journal::RecordTime()> make_record_time_source(const local_time::ClockService& clock_service,
                                                             const shared::Clock& wall_clock,
                                                             const journal::JournalWriter& writer);

}  // namespace app
