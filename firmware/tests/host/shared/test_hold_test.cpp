#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "fakes/fake_clock.h"
#include "fakes/memory_kv_store.h"
#include "shared/service/held_kv_store.h"
#include "shared/service/offset_clock.h"

// The test builds' clock jump and write hold (docs/DEVELOPMENT.md, "Simulating the day on the board").

TEST_CASE("an offset clock reads the inner clock plus its offset, the uptime unchanged") {
  FakeClock inner;
  inner.unix_s = 1'800'000'000;
  inner.uptime_ms = 5000;
  shared::OffsetClock clock(inner);
  CHECK(clock.get_unix_s() == 1'800'000'000);
  CHECK_FALSE(clock.has_offset());
  clock.jump_to(1'800'003'600);
  CHECK(clock.has_offset());
  CHECK(clock.get_offset_s() == 3600);
  CHECK(clock.get_unix_s() == 1'800'003'600);
  CHECK(clock.get_uptime_ms() == 5000);
  inner.advance_s(10);  // the jumped clock runs on with the real one
  CHECK(clock.get_unix_s() == 1'800'003'610);
  CHECK(clock.get_uptime_ms() == 15'000);
  clock.jump_to(1'799'990'000);  // back in time too
  CHECK(clock.get_unix_s() == 1'799'990'000);
  clock.clear_offset();
  CHECK_FALSE(clock.has_offset());
  CHECK(clock.get_unix_s() == inner.unix_s);
}

TEST_CASE("a held store reads as before and writes, erases nothing while the hold is on") {
  MemoryKvStore inner;
  REQUIRE(inner.write_string("c0", "{\"v\":5}"));
  shared::WriteHold hold;
  std::vector<std::string> lines;
  hold.log = [&lines](std::string_view line) { lines.emplace_back(line); };
  shared::HeldKvStore store(inner, hold, "commute");
  REQUIRE(store.write_string("order", "[\"c0\"]"));  // no hold: passed on
  CHECK(inner.get_write_count() == 2);

  hold.set(shared::HoldReason::clock_jump, true);
  CHECK(hold.is_on());
  const shared::Result<void> written = store.write_string("seen_c0_r0", "20261215");
  REQUIRE_FALSE(written);
  CHECK(written.error() == shared::Error::unsupported);  // the app's read-only answer: RAM only this run
  CHECK_FALSE(store.erase_key("c0"));
  CHECK_FALSE(store.erase_all_keys());
  CHECK(inner.get_write_count() == 2);
  CHECK(inner.get_erase_count() == 0);
  CHECK(store.read_string("c0").value() == "{\"v\":5}");
  CHECK_FALSE(store.is_empty());
  // The key only, never the value (network/wifi holds passwords).
  CHECK(lines == std::vector<std::string>{"test hold: commute/seen_c0_r0 not written",
                                          "test hold: commute/c0 not erased", "test hold: commute/* not erased"});

  hold.set(shared::HoldReason::soak, true);
  hold.set(shared::HoldReason::clock_jump, false);
  CHECK(hold.is_on());  // the soak still holds
  CHECK_FALSE(store.write_string("seen_c0_r0", "20261215"));
  hold.set(shared::HoldReason::soak, false);
  CHECK_FALSE(hold.is_on());
  REQUIRE(store.write_string("seen_c0_r0", "20261213"));
  CHECK(inner.get_write_count() == 3);
}
