// app::HaStart (app/service/ha_start.h): Home Assistant in the app's start, over the real HaService and SyncService
// on fakes. A normal start connects at the first link up, a safe start never does, and the server being unreachable
// never holds Home Assistant back (D3).
#include "app/service/ha_start.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "demo/memory_journal_files.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_ha_discovery.h"
#include "fakes/fake_ha_http_client.h"
#include "fakes/fake_http_client.h"
#include "fakes/fake_scheduler.h"
#include "fakes/fake_ws_client.h"
#include "fakes/memory_kv_store.h"
#include "history/service/load_training.h"
#include "history/service/training_store.h"
#include "home_assistant/model/ha_session.h"
#include "home_assistant/service/ha_service.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "sync/model/server_address.h"
#include "sync/model/sync_rules.h"
#include "sync/service/sync_service.h"

using app::StartMode;
using home_assistant::HaStatus;

namespace {

constexpr const char* kServerText = "192.168.8.178:8787";
constexpr const char* kSyncToken = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

journal::WriterId make_writer_id() { return journal::RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value(); }

// The device's two connections on one scheduler: Home Assistant (HaService on the fake socket and HTTP client) and
// sync (SyncService on FakeHttpClient, which answers only when the test says so).
struct HaStartRig {
  FakeScheduler scheduler;
  FakeClock clock;
  FakeHaHttpClient ha_http;
  FakeWsClient ws;
  FakeHaDiscovery discovery;
  MemoryKvStore ha_store;
  home_assistant::HaService ha{ha_http, ws, discovery, ha_store, clock, scheduler};

  FakeHttpClient sync_http;
  MemoryKvStore sync_store;
  demo::MemoryJournalFiles files;
  journal::Journal journal{files, false};
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore training{writer};
  std::unique_ptr<server_sync::SyncService> sync;
  std::unique_ptr<app::HaStart> ha_start;
  size_t answered_count = 0;  // sync requests answered so far

  HaStartRig() {
    clock.unix_s = 1000;
    REQUIRE(history::load_training(journal, training, make_writer_id));
  }

  // Logged in before this start, with a fresh token.
  void store_ha_session() {
    const home_assistant::HaSession session{"http://homeassistant.local:8123", "caw", "A", "R", 2800};
    REQUIRE(ha_store.write_string("login", home_assistant::encode_login_record(session)));
    REQUIRE(ha_store.write_string("tokens", home_assistant::encode_token_record(session)));
  }

  // Paired with the server before this start.
  void store_pairing() {
    REQUIRE(sync_store.write_string("server", kServerText));
    REQUIRE(sync_store.write_string("token", kSyncToken));
  }

  // As AppController does: sync starts, then Home Assistant's start.
  void start(StartMode mode) {
    sync = std::make_unique<server_sync::SyncService>(server_sync::SyncPorts{.http = sync_http,
                                                                             .journal = writer,
                                                                             .training = training,
                                                                             .store = sync_store,
                                                                             .scheduler = scheduler,
                                                                             .record_time = [] {
                                                                               return journal::RecordTime{0, false};
                                                                             },
                                                                             .device_name = "SIBYL SYSTEM OS"});
    sync->start();
    ha_start = std::make_unique<app::HaStart>(ha, *sync, mode);
    ha_start->start();
  }

  // Moves time forward, then runs the jobs that come due now (the journal writer's answers, sync's next steps).
  void advance(uint32_t ms) {
    scheduler.advance_ms(ms);
    for (int turn = 0; turn < 1'000 && scheduler.has_due(); ++turn) scheduler.run_due();
  }

  void set_link(bool is_up) {
    sync->set_link_up(is_up);
    ha_start->set_link_up(is_up);
  }

  // Every sync request sent and not yet answered gets network_unreachable.
  void answer_sync_unreachable() {
    for (; answered_count < sync_http.sent.size(); ++answered_count) {
      sync_http.answer(answered_count, std::unexpected(shared::Error::network_unreachable));
    }
  }

  void connect_ha() {
    ws.open();
    ws.receive(R"({"type":"auth_required"})");
    ws.receive(R"({"type":"auth_ok"})");
  }
};

}  // namespace

TEST_CASE_FIXTURE(HaStartRig, "ha_start: a normal start connects Home Assistant at the first link up") {
  store_ha_session();
  start(StartMode::normal);
  CHECK(ha.has_session());  // read at once: the Settings row knows before Wi-Fi
  CHECK(ws.start_count == 0);
  set_link(false);  // joining
  advance(5'000);
  CHECK(ws.start_count == 0);
  set_link(true);
  CHECK(ws.start_count == 1);
  CHECK(ws.started_url == "ws://homeassistant.local:8123/api/websocket");
  connect_ha();
  CHECK(ha.get_status() == HaStatus::connected);
  // A drop and the link back: the same service, never started a second time.
  set_link(false);
  set_link(true);
  advance(5'000);
  CHECK(ws.start_count == 1);
  CHECK(ha.get_status() == HaStatus::connected);
}

TEST_CASE_FIXTURE(HaStartRig, "ha_start: a normal start without a session stays logged out") {
  start(StartMode::normal);
  set_link(true);
  advance(60'000);
  CHECK(ws.start_count == 0);
  CHECK(ha_http.pending.empty());
  CHECK(ha.get_status() == HaStatus::logged_out);
}

TEST_CASE_FIXTURE(HaStartRig, "ha_start: a safe start never starts Home Assistant") {
  store_ha_session();
  start(StartMode::safe);
  set_link(true);
  set_link(false);
  set_link(true);
  advance(60'000);
  CHECK(ws.start_count == 0);
  CHECK(ha_http.pending.empty());
  CHECK_FALSE(ha.has_session());  // not even read
  CHECK(ha.get_server_address().empty());
}

TEST_CASE_FIXTURE(HaStartRig, "ha_start: the server's address is on the allowlist from the start, unasked") {
  store_pairing();
  start(StartMode::normal);
  CHECK(ha.get_server_address() == kServerText);
  CHECK(sync_http.sent.empty());  // read from the sync store, nothing sent for it
}

TEST_CASE_FIXTURE(HaStartRig, "ha_start: an unpaired device's new address reaches the allowlist, no status change") {
  start(StartMode::normal);
  CHECK(ha.get_server_address().empty());
  advance(0);  // sync's start announcement
  int announced_count = 0;
  sync->on_status_changed = [&announced_count] { ++announced_count; };
  // The Server page saves an address: sync's status stays not paired, so the app refreshes after the save.
  REQUIRE(sync->set_server_address(*server_sync::parse_server_address("10.0.0.5:9000")));
  advance(0);
  CHECK(announced_count == 0);
  ha_start->refresh_server_address();
  CHECK(ha.get_server_address() == "10.0.0.5:9000");
}

TEST_CASE_FIXTURE(HaStartRig, "ha_start: Home Assistant connects with the server unreachable (D3)") {
  store_ha_session();
  store_pairing();
  start(StartMode::normal);
  set_link(true);
  CHECK(ws.start_count == 1);  // at the link, before sync has sent anything
  advance(server_sync::kLinkUpDelayMs);
  REQUIRE_FALSE(sync_http.sent.empty());  // sync's cycle is out, waiting for the server
  connect_ha();
  CHECK(ha.get_status() == HaStatus::connected);
  // The server never answers but network_unreachable, cycle after cycle; Home Assistant stays up.
  for (int round = 0; round < 5; ++round) {
    answer_sync_unreachable();
    advance(60'000);
  }
  answer_sync_unreachable();
  CHECK(sync->get_status().state == server_sync::SyncState::offline);
  CHECK(ha.get_status() == HaStatus::connected);
  CHECK(ws.start_count == 1);
}
