// server_sync::ChangesChannel over FakeWsClient and the real SyncService (SyncRig): a pull shows that it was asked for.
#include "sync/service/changes_channel.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "fakes/fake_ws_client.h"
#include "app/model/running_rest.h"
#include "app/service/shown_live_state.h"
#include "sync/model/changes_message.h"
#include "sync_test_support.h"

namespace {

using server_sync::SyncState;

std::string make_message(int64_t change_no, int64_t server_time_ms = sync_test::kStartMs) {
  return R"({"type":"changes","change_no":)" + std::to_string(change_no) + R"(,"server_time_ms":)" +
         std::to_string(server_time_ms) + "}";
}

struct Rig {
  sync_test::SyncRig sync;
  FakeWsClient ws;
  std::vector<std::string> lines;
  std::unique_ptr<server_sync::ChangesChannel> channel;
  bool is_target_gone = false;

  Rig() = default;
  // Made after the sync is set up: SyncRig::restart builds the service again.
  void make_channel() {
    channel = std::make_unique<server_sync::ChangesChannel>(
        ws, *sync.service, sync.scheduler, [this] {
          return is_target_gone ? std::nullopt : sync.service->get_channel_target();
        });
    channel->log = [this](std::string_view line) { lines.emplace_back(line); };
    sync.service->on_pairing_changed = [this](bool is_paired) {
      if (is_paired) {
        channel->on_paired();
      } else {
        channel->on_unpaired();
      }
    };
  }

  // Paired and synced, the channel started, linked up and open.
  void open_channel() {
    sync.pair_and_sync();
    make_channel();
    channel->start();
    channel->set_link_up(true);
    sync.advance(1'000);
    REQUIRE(ws.start_count == 1);
    ws.open();
  }

  size_t count_pulls() const {
    return static_cast<size_t>(std::ranges::count_if(sync.http.requests, [](const auto& sent) {
      return sent.line.starts_with("GET /api/v1/changes");
    }));
  }
  bool has_line(std::string_view text) const { return std::ranges::find(lines, text) != lines.end(); }
};

}  // namespace

TEST_CASE("changes.parses_a_message") {
  const auto message = server_sync::parse_changes_message(make_message(7, 1798106400123));
  REQUIRE(message.has_value());
  CHECK(message->change_no == 7);
  CHECK(message->server_time_ms == 1798106400123);
  for (const char* text : {"", "[]", "{}", R"({"type":"other","change_no":1,"server_time_ms":1})",
                           R"({"type":"changes","server_time_ms":1})", R"({"type":"changes","change_no":1})",
                           R"({"type":"changes","change_no":-1,"server_time_ms":1})",
                           R"({"type":"changes","change_no":1.5,"server_time_ms":1})",
                           R"({"type":"changes","change_no":"1","server_time_ms":1})"}) {
    CAPTURE(text);
    CHECK_FALSE(server_sync::parse_changes_message(text).has_value());
  }
  CHECK_FALSE(server_sync::parse_changes_message(make_message(1) + std::string(256, ' ')).has_value());
}

TEST_CASE("changes.opens_with_the_token_as_bearer") {
  Rig rig;
  rig.open_channel();
  CHECK(rig.ws.started_url == "ws://192.168.8.178:8787/api/v1/stream?live=1");
  CHECK(rig.ws.bearer_token == rig.sync.store.read_string("token").value_or("none"));
  CHECK(rig.has_line("changes channel: open"));
  for (const std::string& line : rig.lines) {
    CHECK(line.find(rig.ws.bearer_token) == std::string::npos);
    CHECK(line.find("192.168") == std::string::npos);
  }
}

TEST_CASE("changes.a_message_above_the_cursor_pulls") {
  Rig rig;
  rig.open_channel();
  rig.sync.add_web(1, 1);
  const size_t pulls = rig.count_pulls();
  rig.ws.receive(make_message(rig.sync.server.get_last_change_no()));
  rig.sync.advance(3'000);
  CHECK(rig.count_pulls() == pulls + 1);
  CHECK(rig.sync.get_marks().pull_cursor == rig.sync.server.get_last_change_no());
}

TEST_CASE("changes.a_broken_message_is_ignored") {
  Rig rig;
  rig.open_channel();
  const size_t pulls = rig.count_pulls();
  rig.ws.receive("{\"type\":");
  rig.sync.advance(3'000);
  CHECK(rig.has_line("changes channel: bad message"));
  CHECK(rig.count_pulls() == pulls);
}

TEST_CASE("changes.4401 stops the channel and syncs") {
  Rig rig;
  rig.open_channel();
  rig.sync.server.revoke();
  const size_t requests = rig.sync.http.requests.size();
  rig.ws.close(4401);
  rig.sync.advance(3'000);
  CHECK(rig.has_line("changes channel: closed 4401"));
  CHECK(rig.sync.http.requests.size() == requests + 1);
  CHECK(rig.sync.service->get_status().state == SyncState::not_paired);
  rig.channel->set_link_up(false);
  rig.channel->set_link_up(true);
  rig.sync.advance(3'600'000);
  CHECK(rig.ws.start_count == 1);
  rig.sync.server.pairing_code = sync_test::kCode;
  REQUIRE(rig.sync.pair() == server_sync::PairResult::paired);
  CHECK(rig.ws.start_count == 2);
}

TEST_CASE("changes.refused_401_stops_the_channel_and_syncs") {
  Rig rig;
  rig.open_channel();
  rig.ws.close(0);
  rig.sync.advance(1'000);
  REQUIRE(rig.ws.start_count == 2);
  const size_t pulls = rig.count_pulls();
  rig.ws.refuse(401);
  rig.sync.advance(3'600'000 / 8);  // under the 15 min cycle
  CHECK(rig.has_line("changes channel: refused 401"));
  CHECK(rig.count_pulls() == pulls + 1);
  CHECK(rig.ws.start_count == 2);
}

TEST_CASE("changes.a_401_during_a_cycle_syncs_again_after_it") {
  Rig rig;
  rig.open_channel();
  rig.sync.server.reply_delay_ms = 500;
  const size_t pulls = rig.count_pulls();
  rig.sync.sync_now();
  rig.ws.close(4401);
  rig.sync.advance(5'000);
  CHECK(rig.count_pulls() == pulls + 2);
}

TEST_CASE("changes.a_drop_reconnects_with_backoff") {
  Rig rig;
  rig.open_channel();
  rig.ws.close(0);
  CHECK(rig.has_line("changes channel: closed 0"));
  uint64_t expected = 1;
  for (const uint32_t delay_ms : {1000u, 2000u, 4000u, 8000u, 16000u, 30000u, 30000u}) {
    CAPTURE(delay_ms);
    rig.sync.advance(delay_ms - 1);
    CHECK(rig.ws.start_count == expected);
    rig.sync.advance(1);
    CHECK(rig.ws.start_count == ++expected);
    if (delay_ms == 2000u) {
      rig.ws.refuse(503);  // any other refusal: as a drop
    } else {
      rig.ws.close(1006);
    }
  }
  CHECK(rig.has_line("changes channel: refused 503"));
}

TEST_CASE("changes.a_socket_open_under_30_s_keeps_its_backoff") {
  Rig rig;
  rig.open_channel();
  size_t expected = 1;
  for (const uint32_t delay_ms : {1000u, 2000u, 4000u, 8000u}) {
    CAPTURE(delay_ms);
    rig.ws.receive(make_message(0));
    rig.sync.advance(29'999);
    rig.ws.close(0);
    rig.sync.advance(delay_ms - 1);
    CHECK(rig.ws.start_count == expected);
    rig.sync.advance(1);
    CHECK(rig.ws.start_count == ++expected);
    rig.ws.open();
  }
}

TEST_CASE("changes.a_socket_open_for_30_s_starts_the_backoff_over") {
  Rig rig;
  rig.open_channel();
  rig.ws.close(0);
  rig.sync.advance(1'000);
  rig.ws.close(0);
  rig.sync.advance(2'000);
  REQUIRE(rig.ws.start_count == 3);
  rig.ws.open();
  rig.sync.advance(30'000);
  rig.ws.close(0);
  rig.sync.advance(1'000);
  CHECK(rig.ws.start_count == 4);
}

TEST_CASE("changes.a_stable_connection_ends_an_offline_backoff_once") {
  Rig rig;
  rig.open_channel();
  rig.sync.server.is_reachable = false;
  rig.ws.close(1006);
  rig.sync.log_set();
  rig.sync.advance(520'000);  // pushes after 1 s, then 30, 60, 120 and 300 s later: five failures
  REQUIRE(rig.sync.has_log("next in 900 s"));
  rig.sync.server.is_reachable = true;
  const size_t pushes = rig.sync.http.count("POST /api/v1/sync");
  rig.ws.open();
  rig.sync.advance(29'999);
  CHECK(rig.sync.http.count("POST /api/v1/sync") == pushes);
  rig.sync.advance(1);
  rig.sync.advance(3'000);
  CHECK(rig.sync.http.count("POST /api/v1/sync") == pushes + 1);
  CHECK(rig.sync.count_own_on_server() == 2);
  CHECK(rig.sync.service->get_status().state == SyncState::synced);
  const size_t requests = rig.sync.http.requests.size();
  rig.sync.advance(600'000);
  CHECK(rig.sync.http.requests.size() == requests);
}

TEST_CASE("changes.a_stable_connection_leaves_a_refused_backoff") {
  Rig rig;
  rig.open_channel();
  rig.sync.http.next_server_time_ms = sync_test::kStartMs;
  rig.sync.http.alter_stamped_reply = [](shared::HttpResponse& reply) { reply.status_code = 403; };
  rig.sync.sync_now();
  REQUIRE(rig.sync.service->get_status().state == SyncState::refused);
  const size_t requests = rig.sync.http.requests.size();
  rig.sync.advance(60'000);
  CHECK(rig.sync.http.requests.size() == requests);
}

TEST_CASE("changes.a_rejected_token_closes_the_channel") {
  Rig rig;
  rig.open_channel();
  rig.sync.server.revoke();
  rig.sync.sync_now();  // the sync reads the 401 before the channel hears of it
  rig.sync.advance(3'000);
  REQUIRE(rig.sync.service->get_status().state == SyncState::not_paired);
  CHECK_FALSE(rig.ws.is_open);
  rig.sync.advance(3'600'000);
  CHECK(rig.ws.start_count == 1);
}

TEST_CASE("changes.a_message_without_a_target_is_ignored") {
  Rig rig;
  rig.open_channel();
  rig.sync.add_web(1, 1);
  const size_t pulls = rig.count_pulls();
  rig.is_target_gone = true;
  rig.ws.receive(make_message(rig.sync.server.get_last_change_no()));
  rig.sync.advance(3'000);
  CHECK(rig.count_pulls() == pulls);
}

TEST_CASE("changes.link_back_tries_after_a_second") {
  Rig rig;
  rig.open_channel();
  for (int i = 0; i < 4; ++i) {
    rig.ws.close(0);
    rig.sync.advance(30'000);
  }
  rig.ws.close(0);
  rig.channel->set_link_up(false);
  const size_t starts = rig.ws.start_count;
  rig.sync.advance(3'600'000);
  CHECK(rig.ws.start_count == starts);
  rig.channel->set_link_up(true);
  rig.sync.advance(999);
  CHECK(rig.ws.start_count == starts);
  rig.sync.advance(1);
  CHECK(rig.ws.start_count == starts + 1);
  rig.channel->set_link_up(false);
  CHECK_FALSE(rig.ws.is_open);
}

TEST_CASE("changes.not_paired_is_never_started") {
  Rig rig;
  rig.sync.set_address();
  rig.sync.link_up();
  rig.make_channel();
  rig.channel->start();
  rig.channel->set_link_up(true);
  rig.sync.advance(3'600'000);
  CHECK(rig.ws.start_count == 0);
  REQUIRE(rig.sync.pair() == server_sync::PairResult::paired);
  CHECK(rig.ws.start_count == 1);  // on_paired
}

TEST_CASE("changes.a_channel_never_started_stays_closed") {
  Rig rig;
  rig.sync.pair_and_sync();
  rig.make_channel();
  rig.channel->set_link_up(true);
  rig.channel->on_paired();
  rig.sync.advance(60'000);
  CHECK(rig.ws.start_count == 0);
}

TEST_CASE("changes.unpair_closes_the_channel") {
  Rig rig;
  rig.open_channel();
  REQUIRE(rig.sync.service->unpair());
  CHECK_FALSE(rig.ws.is_open);
  rig.sync.advance(3'600'000);
  CHECK(rig.ws.start_count == 1);
}

// The live session state (shared live state): the stream opened with ?live=1 carries the server's decision.
namespace {

const std::string kLiveText =
    R"({"type":"live","db_id":"db0000000000000000000000000000d1","change_no":42,"server_time_ms":1798106400123,)"
    R"("session":{"id":"50000000000000000000000000000001","twins":["50000000000000000000000000000002"],)"
    R"("routine_id":"a0000000000000000000000000000001","variant":2,"started_at_ms":1797872520000,)"
    R"("ends_at_ms":1797879720000,"last_set":{"id":"5e000000000000000000000000000001",)"
    R"("exercise_id":"e0000000000000000000000000000001","logged_at_ms":1797872520000},)"
    R"("rest":{"set_id":"5e000000000000000000000000000001","ends_at_ms":1797872610000,"total_ms":90000},)"
    R"("next":{"exercise_id":"e0000000000000000000000000000001","set_no":2}}})";

}  // namespace

TEST_CASE("changes channel: asks for live and hands a live message on") {
  Rig rig;
  rig.open_channel();
  CHECK(rig.ws.started_url.ends_with("/api/v1/stream?live=1"));
  std::vector<session::LiveState> got;
  rig.channel->on_live = [&got](session::LiveState live) { got.push_back(std::move(live)); };
  const size_t pulls = rig.count_pulls();
  rig.ws.receive(kLiveText);
  rig.sync.settle();
  REQUIRE(got.size() == 1);
  CHECK(rig.count_pulls() == pulls);  // a live message pulls nothing
  const session::LiveState& live = got.front();
  CHECK(live.db_id == "db0000000000000000000000000000d1");
  CHECK(live.change_no == 42);
  REQUIRE(live.session.has_value());
  CHECK(live.session->id.to_hex() == "50000000000000000000000000000001");
  REQUIRE(live.session->twins.size() == 1);
  CHECK(live.session->twins[0].to_hex() == "50000000000000000000000000000002");
  CHECK(live.session->routine_id->to_hex() == "a0000000000000000000000000000001");
  CHECK(live.session->variant_index == 1);
  CHECK(live.session->started_at_ms == 1797872520000);
  CHECK(live.session->ends_at_ms == 1797879720000);
  CHECK(live.session->last_set_id.to_hex() == "5e000000000000000000000000000001");
  CHECK(live.session->last_exercise_id.to_hex() == "e0000000000000000000000000000001");
  CHECK(live.session->last_logged_at_ms == 1797872520000);
  CHECK(live.session->rest_set_id->to_hex() == "5e000000000000000000000000000001");
  CHECK(live.session->rest_ends_at_ms == 1797872610000);
  CHECK(live.session->rest_total_ms == 90000);
  CHECK(live.session->next_exercise_id->to_hex() == "e0000000000000000000000000000001");
  CHECK(live.session->next_set_no == 2);
  // No session: null.
  rig.ws.receive(R"({"type":"live","db_id":"d","change_no":43,"server_time_ms":1,"session":null})");
  REQUIRE(got.size() == 2);
  CHECK_FALSE(got[1].session.has_value());
  // No routine, variant, rest or next: null each.
  const auto bare = server_sync::parse_live_message(
      R"({"type":"live","db_id":"d","change_no":1,"server_time_ms":1,"session":{"id":"50000000000000000000000000000001",)"
      R"("twins":[],"routine_id":null,"variant":null,"started_at_ms":1,"ends_at_ms":2,"last_set":{"id":)"
      R"("5e000000000000000000000000000001","exercise_id":"e0000000000000000000000000000001","logged_at_ms":1},)"
      R"("rest":null,"next":null}})");
  REQUIRE(bare.has_value());
  REQUIRE(bare->session.has_value());
  CHECK_FALSE(bare->session->routine_id.has_value());
  CHECK(bare->session->variant_index == -1);
  CHECK_FALSE(bare->session->rest_set_id.has_value());
  CHECK_FALSE(bare->session->next_exercise_id.has_value());
}

TEST_CASE("changes channel: a live message over 1 KiB is dropped") {
  Rig rig;
  rig.open_channel();
  int count = 0;
  rig.channel->on_live = [&count](session::LiveState) { ++count; };
  std::string padded = kLiveText;
  padded.insert(padded.size() - 1, std::string(1025 - padded.size(), ' '));
  REQUIRE(padded.size() == 1025);
  rig.ws.receive(padded);
  CHECK(count == 0);
  CHECK(rig.has_line("changes channel: bad message"));
  padded.erase(padded.size() - 2, 1);  // 1024 bytes: taken
  rig.ws.receive(padded);
  CHECK(count == 1);
  for (const char* text :
       {R"({"type":"live"})", R"({"type":"live","db_id":"d","change_no":-1,"server_time_ms":1,"session":null})",
        R"({"type":"live","db_id":"d","change_no":1,"server_time_ms":1,"session":{"id":"x"}})"}) {
    CAPTURE(text);
    CHECK_FALSE(server_sync::parse_live_message(text).has_value());
  }
}

TEST_CASE("changes channel: a changes message still pulls") {
  Rig rig;
  rig.open_channel();
  int count = 0;
  rig.channel->on_live = [&count](session::LiveState) { ++count; };
  rig.sync.add_web(1, 1);
  const size_t pulls = rig.count_pulls();
  rig.ws.receive(make_message(rig.sync.server.get_last_change_no()));
  rig.sync.settle();
  CHECK(rig.count_pulls() == pulls + 1);
  CHECK(count == 0);
  CHECK_FALSE(rig.has_line("changes channel: bad message"));
}

// Security review: a teardown on the board's side ends the server's state as a drop does.
namespace {

// The shown live state wired as AppController wires it, over the real channel and sync.
struct ShownRig : Rig {
  ShownRig() {
    open_channel();
    channel->on_live = [this](session::LiveState live) { shown.on_live(std::move(live)); };
    channel->on_open_changed = [this](bool is_open) { shown.on_channel(is_open); };
    sync.service->on_pairing_changed = [this](bool is_paired) {
      if (is_paired) {
        channel->on_paired();
      } else {
        channel->on_unpaired();
      }
      shown.on_unpaired();
    };
    shown.on_channel(true);  // it opened before the hooks were set
    std::string text = kLiveText;
    const std::string db = sync.service->get_marks().db_id;
    text.replace(text.find("db0000000000000000000000000000d1"), 32, db);
    ws.receive(text);
    REQUIRE(shown.is_online());
  }
  app::ShownLiveState shown{{.get_db_id = [this] { return sync.service->get_marks().db_id; },
                             .get_acked_seq = [this] { return sync.service->get_marks().acked_seq; },
                             .is_paired = [this] { return sync.service->get_channel_target().has_value(); }}};
};

}  // namespace

TEST_CASE("changes channel: unpairing drops the shown state back to the board's own") {
  ShownRig rig;
  REQUIRE(rig.sync.service->unpair().has_value());
  rig.sync.settle();
  CHECK_FALSE(rig.shown.is_online());
  const auto& state = rig.sync.training->get_state();
  CHECK(rig.shown.get(state, sync_test::kStartMs) == app::decide_live_state(state, sync_test::kStartMs));
}

TEST_CASE("changes channel: link down drops the shown state back to the board's own") {
  ShownRig rig;
  rig.channel->set_link_up(false);
  CHECK_FALSE(rig.shown.is_online());
  // Not paired any more, even with a stream that says open: never online.
  ShownRig other;
  other.sync.service->on_pairing_changed = {};  // a teardown that reports nothing
  REQUIRE(other.sync.service->unpair().has_value());
  CHECK_FALSE(other.shown.is_online());
}
