#include "journal/model/record_time.h"

#include <doctest/doctest.h>

#include "local_time/model/stockholm_time.h"

using journal::kBuildFloorUnixMs;
using journal::make_record_time;

TEST_CASE("record_time.known_clock_is_exact") {
  const auto time = make_record_time(true, kBuildFloorUnixMs - 5000, 123, kBuildFloorUnixMs + 999);
  CHECK(time.unix_ms == kBuildFloorUnixMs - 5000);
  CHECK_FALSE(time.is_approximate);
}

TEST_CASE("record_time.unknown_clock_is_floor_plus_uptime") {
  const int64_t floor = kBuildFloorUnixMs + 60'000;
  const auto time = make_record_time(false, 42, 1500, floor);
  CHECK(time.unix_ms == floor + 1500);
  CHECK(time.is_approximate);
}

TEST_CASE("record_time.floor_is_never_before_the_build") {
  CHECK(make_record_time(false, 0, 10, 0).unix_ms == kBuildFloorUnixMs + 10);
  CHECK(local_time::from_stockholm({2026, 12, 24}, 0, 0, kBuildFloorUnixMs / 1000) * 1000 == kBuildFloorUnixMs);
}
