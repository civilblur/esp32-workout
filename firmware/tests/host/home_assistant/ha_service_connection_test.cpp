// Copied from esp32-music-display tests/host/home_assistant/ha_service_connection_test.cpp at a4cb6b61; changed: this repo's fakes and session keys, no templates, time zone or streamed resources; backoff, sent again, message cap, outgoing gate, post, log-out and fetch backoff tests added; a rejected token is refreshed first
#include "home_assistant/service/ha_service.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_discovery.h"
#include "fakes/fake_ha_http_client.h"
#include "fakes/fake_scheduler.h"
#include "fakes/fake_ws_client.h"
#include "fakes/memory_kv_store.h"
#include "home_assistant/model/ha_session.h"
#include "shared/model/json.h"

using home_assistant::EntityState;
using home_assistant::HaStatus;
using home_assistant::HttpMethod;
using shared::Error;

namespace {

constexpr const char* kFreshTokenReply = R"({"access_token":"B","expires_in":1800,"token_type":"Bearer"})";

// Logged in with a fresh token (expires at 2800 s, the clock at 1000 s); the socket is started.
struct ConnectionFixture {
  FakeHaHttpClient http;
  FakeWsClient ws;
  FakeHaDiscovery discovery;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  home_assistant::HaService service{http, ws, discovery, store, clock, scheduler};
  std::vector<EntityState> seen;
  std::vector<std::string> log_lines;

  ConnectionFixture() {
    clock.unix_s = 1000;
    const home_assistant::HaSession session{"http://homeassistant.local:8123", "caw", "A", "R", 2800};
    (void)store.write_string("login", home_assistant::encode_login_record(session));
    (void)store.write_string("tokens", home_assistant::encode_token_record(session));
    service.log = [this](std::string_view line) { log_lines.emplace_back(line); };
    service.start();
  }

  void connect() {
    ws.open();
    ws.receive(R"({"type":"auth_required"})");
    ws.receive(R"({"type":"auth_ok"})");
  }

  void watch(std::string_view entity_id) {
    service.start_entity_watch(entity_id, [this](const EntityState& e) { seen.push_back(e); });
  }

  int last_sent_id() {
    return static_cast<int>(*shared::get_json_number(shared::parse_json(ws.sent_texts.back())->get(), "id"));
  }

  size_t count_sent(std::string_view part) const {
    return static_cast<size_t>(std::ranges::count_if(
        ws.sent_texts, [part](const std::string& text) { return text.find(part) != std::string::npos; }));
  }

  // Runs the one backoff job waiting, at its due time.
  void run_next_job() {
    REQUIRE(scheduler.get_next_due_ms().has_value());
    scheduler.advance_ms(static_cast<uint32_t>(*scheduler.get_next_due_ms() - scheduler.get_now_ms()));
  }
};

}  // namespace

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: authenticates the socket and subscribes watches") {
  watch("media_player.k");
  CHECK(ws.started_url == "ws://homeassistant.local:8123/api/websocket");
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  CHECK(ws.sent_texts.back().find("\"access_token\":\"A\"") != std::string::npos);
  ws.receive(R"({"type":"auth_ok"})");
  CHECK(service.get_status() == HaStatus::connected);
  CHECK(ws.sent_texts.back().find("\"type\":\"subscribe_entities\"") != std::string::npos);
  CHECK(ws.sent_texts.back().find("media_player.k") != std::string::npos);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: delivers entity changes to the watch") {
  watch("media_player.k");
  connect();
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"media_player.k":{"s":"playing","a":{}}}}})");
  REQUIRE(seen.size() == 1);
  CHECK(seen[0].state == "playing");
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: calls the watch only when its entity really changed") {
  watch("media_player.k");
  connect();
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"media_player.k":{"s":"playing","a":{"x":"1"}}}}})");
  ws.receive(R"({"id":1,"type":"event","event":{"c":{"media_player.k":{"+":{"lu":1731650000.5}}}}})");
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"light.other":{"s":"on"}}}})");
  ws.receive(R"({"id":1,"type":"event","event":{"c":{"media_player.k":{"+":{"a":{"x":"2"}}}}}})");
  REQUIRE(seen.size() == 2);  // added, then the attribute; not the timestamp, not another entity
  CHECK(seen[1].state == "playing");
  CHECK(get_entity_attribute(seen[1], "x") == "2");
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: gives each watcher of one entity its changes") {
  std::vector<EntityState> other_seen;
  watch("sensor.co2");
  service.start_entity_watch("sensor.co2", [&](const EntityState& e) { other_seen.push_back(e); }, "other");
  connect();
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"sensor.co2":{"s":"710"}}}})");
  CHECK(seen.size() == 1);
  CHECK(other_seen.size() == 1);
  service.stop_entity_watch("sensor.co2", "other");
  ws.receive(R"({"id":1,"type":"event","event":{"c":{"sensor.co2":{"+":{"s":"720"}}}}})");
  CHECK(seen.size() == 2);  // the other watcher keeps the entity
  CHECK(other_seen.size() == 1);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: reconnect resubscribes and marks states as sent again") {
  watch("light.a");
  watch("binary_sensor.b");
  connect();
  ws.close(1006);
  CHECK(service.get_status() == HaStatus::unreachable);
  CHECK(scheduler.get_next_due_ms() == 1000);
  scheduler.advance_ms(1000);
  CHECK(ws.start_count == 2);
  ws.sent_texts.clear();
  clock.uptime_ms = 10'000;
  connect();
  REQUIRE(count_sent("\"type\":\"subscribe_entities\"") == 1);
  CHECK(count_sent("unsubscribe") == 0);
  CHECK(ws.sent_texts.back().find("light.a") != std::string::npos);
  CHECK(ws.sent_texts.back().find("binary_sensor.b") != std::string::npos);
  clock.uptime_ms += 2'999;
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"light.a":{"s":"on"}}}})");
  REQUIRE(seen.size() == 1);
  CHECK(seen[0].is_resent);
  clock.uptime_ms += 1;  // the quiet window is over
  ws.receive(R"({"id":1,"type":"event","event":{"c":{"light.a":{"+":{"s":"off"}}}}})");
  REQUIRE(seen.size() == 2);
  CHECK_FALSE(seen[1].is_resent);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: auth_invalid twice backs off") {
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  ws.receive(R"({"type":"auth_invalid"})");
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
  http.send_reply(0, 200, kFreshTokenReply);
  CHECK(ws.start_count == 2);
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  CHECK(ws.sent_texts.back().find("\"access_token\":\"B\"") != std::string::npos);
  ws.receive(R"({"type":"auth_invalid"})");  // rejected again with the fresh token
  CHECK(http.pending.size() == 1);            // no second refresh
  CHECK(service.get_status() == HaStatus::unreachable);
  scheduler.advance_ms(999);
  CHECK(ws.start_count == 2);
  CHECK(http.pending.size() == 1);
  scheduler.advance_ms(1);
  REQUIRE(http.pending.size() == 2);  // after the backoff: a refresh, never the rejected token again
  CHECK(http.pending[1].request.url.ends_with("/auth/token"));
  CHECK(ws.start_count == 2);
  http.send_reply(1, 200, R"({"access_token":"C","expires_in":1800,"token_type":"Bearer"})");
  CHECK(ws.start_count == 3);  // the next socket only after the backoff and the refresh
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  ws.receive(R"({"type":"auth_invalid"})");  // C rejected too
  CHECK(http.pending.size() == 2);            // no refresh at once
  CHECK(*scheduler.get_next_due_ms() - scheduler.get_now_ms() == 2000);  // the backoff keeps growing
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a rejected token is refreshed before the next socket") {
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  ws.receive(R"({"type":"auth_invalid"})");
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
  http.send_failure(0, Error::network_unreachable);
  CHECK(service.get_status() == HaStatus::unreachable);
  run_next_job();
  CHECK(ws.start_count == 1);  // no socket with the rejected token A
  REQUIRE(http.pending.size() == 2);
  CHECK(http.pending[1].request.url.ends_with("/auth/token"));
  http.send_reply(1, 200, kFreshTokenReply);
  CHECK(ws.start_count == 2);
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  CHECK(ws.sent_texts.back().find("\"access_token\":\"B\"") != std::string::npos);
  ws.receive(R"({"type":"auth_invalid"})");  // the fresh token rejected: backs off, no refresh at once
  CHECK(http.pending.size() == 2);
  CHECK(service.get_status() == HaStatus::unreachable);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a refresh that works resets the backoff") {
  connect();
  clock.advance_s(1800);  // the token is stale
  service.fetch_resource("/api/states", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  http.send_reply(0, 403, "<html>");
  run_next_job();
  service.fetch_resource("/api/states", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  REQUIRE(http.pending.size() == 2);
  http.send_reply(1, 403, "<html>");
  run_next_job();
  service.fetch_resource("/api/states", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  REQUIRE(http.pending.size() == 3);
  CHECK(http.pending[2].request.url.ends_with("/auth/token"));
  http.send_reply(2, 200, kFreshTokenReply);
  ws.close(1006);
  CHECK(*scheduler.get_next_due_ms() - scheduler.get_now_ms() == 1000);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a refused upgrade backs off") {
  ws.refuse(502);
  CHECK(service.get_status() == HaStatus::unreachable);
  CHECK(scheduler.get_next_due_ms() == 1000);
  scheduler.advance_ms(1000);
  CHECK(ws.start_count == 2);
  ws.refuse(502);
  CHECK(scheduler.get_next_due_ms() == 1000 + 2000);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: oversized message is dropped and logged") {
  watch("light.a");
  connect();
  const std::string padding(300 * 1024, 'x');
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"light.a":{"s":"on","a":{"x":")" + padding + R"("}}}}})");
  CHECK(seen.empty());
  CHECK(std::ranges::count(log_lines, std::string{"home assistant: message too large"}) == 1);
  ws.receive(R"({"id":1,"type":"event","event":{"a":{"light.a":{"s":"on"}}}})");
  CHECK(seen.size() == 1);  // the next message is read as usual
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: reconnects soon after Wi-Fi is back and not after its backoff") {
  connect();
  service.set_network_up(false);
  ws.close(0);
  for (int attempt = 0; attempt < 5; ++attempt) {
    run_next_job();
    ws.close(0);
  }
  REQUIRE(scheduler.get_pending_count() == 1);
  CHECK(*scheduler.get_next_due_ms() - scheduler.get_now_ms() == 30'000);
  const size_t start_count = ws.start_count;
  service.set_network_up(true);
  service.set_network_up(true);  // the same link again: nothing more
  REQUIRE(scheduler.get_pending_count() == 2);
  CHECK(*scheduler.get_next_due_ms() - scheduler.get_now_ms() == 1000);
  scheduler.advance_ms(1000);
  CHECK(ws.start_count == start_count + 1);
  scheduler.advance_ms(30'000);  // the 30 s wait it replaced starts nothing
  CHECK(ws.start_count == start_count + 1);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: leaves a working connection alone when Wi-Fi is reported up") {
  connect();
  service.set_network_up(false);
  service.set_network_up(true);
  CHECK(service.get_status() == HaStatus::connected);
  CHECK(scheduler.get_pending_count() == 0);
  CHECK(ws.start_count == 1);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a call fails fast when offline") {
  connect();
  ws.close(1006);
  const size_t sent_count = ws.sent_texts.size();
  std::optional<shared::Result<void>> result;
  service.send_service_call({"media_player", "media_next_track", "media_player.k"},
                            [&](shared::Result<void> r) { result = r; });
  CHECK(result->error() == Error::network_unreachable);
  CHECK(ws.sent_texts.size() == sent_count);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a waiting call fails when the socket drops") {
  connect();
  std::optional<shared::Result<void>> result;
  service.send_service_call({"script", "turn_on", "script.music"}, [&](shared::Result<void> r) { result = r; });
  CHECK_FALSE(result.has_value());
  ws.close(1006);
  CHECK(result->error() == Error::network_unreachable);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a call maps the HA result") {
  connect();
  std::optional<shared::Result<void>> first;
  std::optional<shared::Result<void>> second;
  service.send_service_call({"media_player", "media_next_track", "media_player.k"},
                            [&](shared::Result<void> r) { first = r; });
  ws.receive(R"({"id":)" + std::to_string(last_sent_id()) + R"(,"type":"result","success":true})");
  CHECK(first->has_value());
  service.send_service_call({"media_player", "media_next_track", "media_player.k"},
                            [&](shared::Result<void> r) { second = r; });
  ws.receive(R"({"id":)" + std::to_string(last_sent_id()) +
             R"(,"type":"result","success":false,"error":{"code":"x"}})");
  CHECK(second->error() == Error::remote_rejected);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: fetches a resource with the bearer token") {
  std::optional<shared::Result<std::vector<uint8_t>>> bytes;
  service.fetch_resource("/api/media_player_proxy/media_player.k?token=t", 524288,
                         [&](shared::Result<std::vector<uint8_t>> r) { bytes = r; });
  const home_assistant::HttpRequest& request = http.pending.back().request;
  CHECK(request.method == HttpMethod::get);
  CHECK(request.url == "http://homeassistant.local:8123/api/media_player_proxy/media_player.k?token=t");
  CHECK(request.bearer_token == "A");
  CHECK(request.max_bytes == 524288);
  http.send_reply(http.pending.size() - 1, 200, "jpg");
  CHECK(bytes->value() == std::vector<uint8_t>{'j', 'p', 'g'});
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: posts a JSON body with the bearer token") {
  std::optional<shared::Result<std::vector<uint8_t>>> bytes;
  service.post_resource("/api/states/sensor.workout_week", R"({"state":"3"})",
                        [&](shared::Result<std::vector<uint8_t>> r) { bytes = r; });
  REQUIRE(http.pending.size() == 1);
  const home_assistant::HttpRequest& request = http.pending[0].request;
  CHECK(request.method == HttpMethod::post);
  CHECK(request.url == "http://homeassistant.local:8123/api/states/sensor.workout_week");
  CHECK(request.content_type == "application/json");
  CHECK(request.body == R"({"state":"3"})");
  CHECK(request.bearer_token == "A");
  CHECK(request.max_bytes == 64 * 1024);
  http.send_reply(0, 403, "");
  CHECK(bytes->error() == Error::forbidden);  // a user who may not (the stats sensors' non-admin)
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a post's log path goes on the request, the retry's too") {
  service.post_resource("/api/services/notify/mobile_app_annas_iphone", "{}", [](shared::Result<std::vector<uint8_t>>) {},
                        "/api/services/notify/<redacted>");
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.log_path == "/api/services/notify/<redacted>");
  http.send_reply(0, 401, "");
  REQUIRE(http.pending[1].request.url.ends_with("/auth/token"));
  CHECK(http.pending[1].request.log_path.empty());
  http.send_reply(1, 200, kFreshTokenReply);
  REQUIRE(http.pending.size() == 3);
  CHECK(http.pending[2].request.log_path == "/api/services/notify/<redacted>");
  service.post_resource("/api/states/sensor.workout_week", "{}", [](shared::Result<std::vector<uint8_t>>) {});
  CHECK(http.pending.back().request.log_path.empty());
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a 401 again with a fresh token is forbidden; others stay remote_rejected") {
  std::optional<shared::Result<std::vector<uint8_t>>> bytes;
  service.post_resource("/api/states/sensor.workout_week", R"({"state":"3"})",
                        [&](shared::Result<std::vector<uint8_t>> r) { bytes = r; });
  http.send_reply(0, 401, "");
  REQUIRE(http.pending[1].request.url.ends_with("/auth/token"));
  http.send_reply(1, 200, kFreshTokenReply);
  REQUIRE(http.pending[2].request.url.ends_with("/api/states/sensor.workout_week"));
  http.send_reply(2, 401, "");
  CHECK(bytes->error() == Error::forbidden);
  CHECK(http.pending.size() == 3);  // one refresh, no more
  std::optional<shared::Result<std::vector<uint8_t>>> other;
  service.post_resource("/api/services/notify/x", "{}", [&](shared::Result<std::vector<uint8_t>> r) { other = r; });
  http.send_reply(3, 500, "");
  CHECK(other->error() == Error::remote_rejected);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: retries a fetch once after 401") {
  std::optional<shared::Result<std::vector<uint8_t>>> bytes;
  service.fetch_resource("/api/states", 1024, [&](shared::Result<std::vector<uint8_t>> r) { bytes = r; });
  http.send_reply(0, 401, "");
  CHECK(http.pending[1].request.url.ends_with("/auth/token"));
  http.send_reply(1, 200, kFreshTokenReply);
  CHECK(http.pending[2].request.url.ends_with("/api/states"));
  CHECK(http.pending[2].request.bearer_token == "B");
  http.send_reply(2, 200, "1");
  CHECK(bytes->value() == std::vector<uint8_t>{'1'});
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a 401 after the refresh token was revoked fails without a session") {
  std::optional<shared::Result<std::vector<uint8_t>>> first;
  std::optional<shared::Result<std::vector<uint8_t>>> second;
  service.fetch_resource("/api/states", 1024, [&](shared::Result<std::vector<uint8_t>> r) { first = r; });
  service.fetch_resource("/api/config", 1024, [&](shared::Result<std::vector<uint8_t>> r) { second = r; });
  http.send_reply(0, 401, "");
  REQUIRE(http.pending[2].request.url.ends_with("/auth/token"));
  http.send_reply(2, 400, R"({"error":"invalid_grant"})");  // revoked: logged out
  CHECK_FALSE(service.has_session());
  http.send_reply(1, 401, "");
  REQUIRE(second.has_value());
  CHECK_FALSE(second->has_value());
  CHECK(http.pending.size() == 3);  // no refresh without a session
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a refused fetch refresh keeps the session and backs off") {
  connect();
  clock.advance_s(1800);  // the token is stale
  std::optional<shared::Result<std::vector<uint8_t>>> first;
  std::optional<shared::Result<std::vector<uint8_t>>> second;
  service.fetch_resource("/api/states", 1024, [&](shared::Result<std::vector<uint8_t>> r) { first = r; });
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
  http.send_reply(0, 403, "<html>");
  CHECK(first->error() == Error::remote_rejected);
  CHECK(service.has_session());
  CHECK(service.get_status() == HaStatus::connected);  // the socket is still up
  service.fetch_resource("/api/states", 1024, [&](shared::Result<std::vector<uint8_t>> r) { second = r; });
  CHECK(http.pending.size() == 1);  // the next refresh is not sent at once
  CHECK(second->error() == Error::network_unreachable);
  scheduler.advance_ms(1000);
  CHECK(ws.start_count == 1);  // the connected socket is left alone
  service.fetch_resource("/api/states", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  REQUIRE(http.pending.size() == 2);  // after the backoff it is
  CHECK(http.pending[1].request.url.ends_with("/auth/token"));
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: fetch to another host is refused") {
  std::optional<shared::Result<std::vector<uint8_t>>> bytes;
  service.fetch_resource("http://evil.example/picture.png?token=t", 1024,
                         [&](shared::Result<std::vector<uint8_t>> r) { bytes = r; });
  CHECK(bytes->error() == Error::outgoing_refused);
  CHECK(http.pending.empty());  // nothing sent
  REQUIRE_FALSE(log_lines.empty());
  CHECK(log_lines.back() == "outgoing refused: evil.example:80 (not set by the owner)");
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: the server address is allowed without the token") {
  service.fetch_resource("http://192.168.1.5:8080/picture.png", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  CHECK(http.pending.empty());  // not set yet
  service.set_server_address("192.168.1.5:8080");
  service.fetch_resource("http://192.168.1.5:8080/picture.png", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.bearer_token.empty());
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a log-out forgets the login in progress for the allowlist") {
  service.start_login("other.local", "caw", "pw");
  CHECK(http.pending.back().request.url == "http://other.local:8123/auth/login_flow");  // allowed while it logs in
  CHECK(service.get_login_ha_url() == "http://other.local:8123");
  CHECK(service.erase_session().has_value());
  CHECK(service.get_login_ha_url().empty());
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: log_out revokes the refresh token and drops the session at once") {
  connect();
  CHECK(service.log_out().has_value());
  CHECK_FALSE(service.has_session());  // before any reply
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(store.read_string("tokens").error() == Error::not_found);
  REQUIRE(http.pending.size() == 1);
  const home_assistant::HttpRequest& request = http.pending[0].request;
  CHECK(request.method == HttpMethod::post);
  CHECK(request.url == "http://homeassistant.local:8123/auth/revoke");
  CHECK(request.content_type == "application/x-www-form-urlencoded");
  CHECK(request.body == "token=R");
  CHECK(request.bearer_token.empty());
  http.send_reply(0, 200, "");  // the reply is ignored
  CHECK(service.get_status() == HaStatus::logged_out);
}

TEST_CASE("ha_service_connection: knows the saved login before it starts (Wi-Fi not up yet)") {
  FakeHaHttpClient http;
  FakeWsClient ws;
  FakeHaDiscovery discovery;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  clock.unix_s = 1000;
  const home_assistant::HaSession session{"http://homeassistant.local:8123", "caw", "A", "R", 2800};
  (void)store.write_string("login", home_assistant::encode_login_record(session));
  (void)store.write_string("tokens", home_assistant::encode_token_record(session));
  home_assistant::HaService service{http, ws, discovery, store, clock, scheduler};
  service.read_stored_session();
  CHECK(service.has_session());
  CHECK(ws.start_count == 0);
  service.fetch_resource("/api/config", 1024, [](shared::Result<std::vector<uint8_t>>) {});
  CHECK(http.pending.empty());  // waits for start (Wi-Fi up)
  service.start();
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.url.ends_with("/api/config"));
}

// R43: one status for every page. Once a connect attempt has failed, the status stays unreachable through every retry
// until a connect succeeds; connecting is said only for the first attempt after boot, a new login or Wi-Fi back.
TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: the first attempt after boot says connecting") {
  CHECK(ws.start_count == 1);
  CHECK(service.get_status() == HaStatus::connecting);
  connect();
  CHECK(service.get_status() == HaStatus::connected);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a retry stays unreachable until a connect succeeds") {
  std::vector<HaStatus> said;
  service.on_status_changed = [&said](HaStatus status) { said.push_back(status); };
  ws.refuse(502);
  for (int attempt = 0; attempt < 3; ++attempt) {
    run_next_job();
    CHECK(service.get_status() == HaStatus::unreachable);
    ws.close(1006);
  }
  CHECK(ws.start_count == 4);
  CHECK(said == std::vector<HaStatus>{HaStatus::unreachable});
  run_next_job();
  connect();
  CHECK(service.get_status() == HaStatus::connected);
  CHECK(said == std::vector<HaStatus>{HaStatus::unreachable, HaStatus::connected});
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a drop after a connect retries as unreachable") {
  connect();
  ws.close(1006);
  run_next_job();
  CHECK(ws.start_count == 2);
  CHECK(service.get_status() == HaStatus::unreachable);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: a stale-token retry stays unreachable during its refresh") {
  ws.refuse(502);
  clock.unix_s = 2790;  // the token is about to expire: the retry refreshes first
  run_next_job();
  REQUIRE(http.pending.size() == 1);
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
  CHECK(service.get_status() == HaStatus::unreachable);
}

TEST_CASE_FIXTURE(ConnectionFixture, "ha_service_connection: the first attempt after Wi-Fi is back says connecting") {
  service.set_network_up(false);
  ws.refuse(502);
  run_next_job();
  ws.close(0);
  service.set_network_up(true);
  CHECK(service.get_status() == HaStatus::unreachable);  // nothing tried yet
  scheduler.advance_ms(1000);
  CHECK(service.get_status() == HaStatus::connecting);
  ws.close(0);
  CHECK(service.get_status() == HaStatus::unreachable);
  run_next_job();
  CHECK(service.get_status() == HaStatus::unreachable);  // failed again: retries stay unreachable
}
