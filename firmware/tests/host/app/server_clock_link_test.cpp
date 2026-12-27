// app::link_server_clock (app/service/server_clock_link.h): the real SyncService and ClockService, as AppController
// links them.
#include <doctest/doctest.h>

#include "app/service/server_clock_link.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_system_time.h"
#include "fakes/fake_ws_client.h"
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

TEST_CASE("app.changes_channel_link") {
  Rig rig;
  rig.sync.pair_and_sync();
  FakeWsClient ws;
  server_sync::ChangesChannel channel{ws, *rig.sync.service, rig.sync.scheduler,
                                      [&rig] { return rig.sync.service->get_channel_target(); }};
  app::link_changes_channel(channel, *rig.sync.service, rig.clock_service);
  channel.start();
  channel.set_link_up(true);
  rig.sync.advance(1'000);
  ws.open();
  // The message's time is not the clock's: only a sync reply's, which its db_id check and the server proof gate.
  ws.receive(R"({"type":"changes","change_no":0,"server_time_ms":1798106400000})");
  rig.sync.settle();
  CHECK_FALSE(rig.clock_service.is_known());
  CHECK(rig.system_time.set_unix_ms_calls.empty());

  REQUIRE(rig.sync.service->unpair());  // the pairing's end closes the channel
  CHECK_FALSE(ws.is_open);
  rig.sync.server.pairing_code = sync_test::kCode;
  REQUIRE(rig.sync.pair() == server_sync::PairResult::paired);
  CHECK(ws.start_count == 2);

  app::unlink_changes_channel(channel, *rig.sync.service);
  CHECK_FALSE(ws.is_open);
  CHECK_FALSE(rig.sync.service->on_pairing_changed);
}
