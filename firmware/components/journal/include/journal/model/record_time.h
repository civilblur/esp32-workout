#pragma once
// The time a new record gets (GLOSSARY "Record time").
#include <cstdint>

namespace journal {

struct RecordTime {
  int64_t unix_ms = 0;
  bool is_approximate = false;
};

// 2026-12-24 00:00 Stockholm: no record of this firmware is older.
inline constexpr int64_t kBuildFloorUnixMs = 1798066800000;

// The wall time when the clock is known, else the floor (at least kBuildFloorUnixMs) plus uptime, approximate.
// The floor is fixed once per run: compute it after the journal is opened (the later of the writer's newest change
// time and the last known date at 00:00 Stockholm) and pass the same value on every call. Reading the newest change
// again after an append would add the uptime once more per record.
RecordTime make_record_time(bool is_clock_known, int64_t wall_unix_ms, int64_t uptime_ms, int64_t floor_unix_ms);

}  // namespace journal
