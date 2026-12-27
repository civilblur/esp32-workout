// app::link_server_clock (app/service/server_clock_link.h): the real SyncService and ClockService, as AppController
// links them.
#include <doctest/doctest.h>

#include "app/service/server_clock_link.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_system_time.h"
#include "fakes/memory_kv_store.h"
#include "sync_test_support.h"

namespace {

struct Rig {
  sync_test::SyncRig sync;
  FakeClock clock;
  MemoryKvStore store;
  FakeSystemTime system_time;
  local_time::ClockService clock_service{clock, sync.scheduler, store, system_time};

  Rig() {
    system_time.clock = &clock;
    app::link_server_clock(*sync.service, clock_service);
    clock_service.start();
    clock_service.set_link_up(true);
  }
  ~Rig() { app::unlink_server_clock(*sync.service); }

  // The next cycle's first reply carries the server's time.
  void sync_with_time(int64_t unix_ms) {
    sync.http.next_server_time_ms = unix_ms;
    sync.sync_now();
    sync.advance(3'000);
  }
};

}  // namespace

TEST_CASE("app.server_clock_link") {
  Rig rig;
  rig.sync.pair_and_sync();
  CHECK_FALSE(rig.clock_service.is_known());
  rig.sync_with_time(sync_test::kStartMs);
  CHECK(rig.clock_service.is_known());
  REQUIRE(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.sync.server.restore(rig.sync.server.take_snapshot());  // another database under the pairing
  rig.sync_with_time(sync_test::kStartMs + 60'000);  // the reply that brings it: not taken
  rig.sync_with_time(sync_test::kStartMs + 60'000);  // the new database's: waits for SNTP
  CHECK(rig.system_time.set_unix_ms_calls.size() == 1);

  rig.system_time.on_synced(rig.clock.get_unix_ms());
  rig.sync.settle();
  rig.sync_with_time(rig.clock.get_unix_ms() + 60'000);
  CHECK(rig.system_time.set_unix_ms_calls.size() == 2);
}
