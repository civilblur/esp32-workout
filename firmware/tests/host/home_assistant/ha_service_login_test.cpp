// Copied from esp32-music-display tests/host/home_assistant/ha_service_login_test.cpp at a4cb6b61; changed: this repo's fakes, no pattern lock or `session` migration; 401, one refresh at a time, 403 page and log tests added; status connecting during the boot refresh; login errors as kinds; cancel_login; a failed login's URL; a restart after a failed log-out
#include "home_assistant/service/ha_service.h"

#include <doctest/doctest.h>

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

using home_assistant::HaStatus;
using home_assistant::LoginErrorKind;
using home_assistant::LoginOutcome;
using home_assistant::LoginOutcomeKind;
using shared::Error;

namespace {

constexpr const char* kInitForm = R"({"type":"form","flow_id":"f1","step_id":"init","errors":{}})";

// A MemoryKvStore whose writes of one key, or erases, can be made to fail.
struct FaultyKvStore final : shared::KvStore {
  MemoryKvStore values;
  std::string failing_write_key;
  bool is_erase_failing = false;

  shared::Result<std::string> read_string(std::string_view key) const override { return values.read_string(key); }
  shared::Result<void> write_string(std::string_view key, std::string_view value) override {
    if (key == failing_write_key && !value.empty()) return std::unexpected(Error::storage_failed);
    return values.write_string(key, value);
  }
  shared::Result<void> erase_key(std::string_view key) override {
    if (is_erase_failing) return std::unexpected(Error::storage_failed);
    return values.erase_key(key);
  }
  shared::Result<void> erase_all_keys() override { return values.erase_all_keys(); }
};

struct LoginFixture {
  FakeHaHttpClient http;
  FakeWsClient ws;
  FakeHaDiscovery discovery;
  FaultyKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  home_assistant::HaService service{http, ws, discovery, store, clock, scheduler};
  std::optional<LoginOutcome> last_outcome;
  std::vector<std::string> log_lines;

  LoginFixture() {
    clock.unix_s = 1000;  // FakeClock overrides virtuals, so it is not an aggregate: no {.unix_s = 1000}
    service.on_login_outcome = [this](const LoginOutcome& outcome) { last_outcome = outcome; };
    service.log = [this](std::string_view line) { log_lines.emplace_back(line); };
  }

  void write_session(int64_t expires_at_s) {
    const home_assistant::HaSession session{"http://homeassistant.local:8123", "caw", "A", "R", expires_at_s};
    REQUIRE(store.write_string("login", home_assistant::encode_login_record(session)).has_value());
    REQUIRE(store.write_string("tokens", home_assistant::encode_token_record(session)).has_value());
  }

  // A login to `host` up to its code exchange, request index `first` + 2.
  void send_login_to_exchange(const char* host) {
    const size_t first = http.pending.size();
    service.start_login(host, "caw", "pw");
    http.send_reply(first, 200, kInitForm);
    http.send_reply(first + 1, 200, R"({"type":"create_entry","result":"c0de"})");
  }
};

}  // namespace

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: starts logged out without a session") {
  service.start();
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(ws.start_count == 0);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: logs in with username and password") {
  service.start_login("homeassistant.local", "caw", "pw");
  CHECK(http.pending[0].request.url == "http://homeassistant.local:8123/auth/login_flow");
  CHECK(http.pending[0].request.max_bytes == 16 * 1024);
  http.send_reply(0, 200, kInitForm);
  CHECK(http.pending[1].request.url == "http://homeassistant.local:8123/auth/login_flow/f1");
  CHECK(http.pending[1].request.body.find("\"username\":\"caw\"") != std::string::npos);
  http.send_reply(1, 200, R"({"type":"create_entry","result":"c0de"})");
  CHECK(http.pending[2].request.url == "http://homeassistant.local:8123/auth/token");
  CHECK(http.pending[2].request.content_type == "application/x-www-form-urlencoded");
  http.send_reply(2, 200, R"({"access_token":"A","expires_in":1800,"refresh_token":"R","token_type":"Bearer"})");
  CHECK(last_outcome->kind == LoginOutcomeKind::logged_in);
  CHECK(store.read_string("login").value().find("pw") == std::string::npos);
  CHECK(store.read_string("tokens").value().find("pw") == std::string::npos);
  CHECK(ws.started_url == "ws://homeassistant.local:8123/api/websocket");
  CHECK(service.get_username() == "caw");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: asks for a two-factor code when HA does") {
  service.start_login("homeassistant.local", "caw", "pw");
  http.send_reply(0, 200, kInitForm);
  http.send_reply(1, 200, R"({"type":"form","flow_id":"f1","step_id":"mfa","errors":{}})");
  CHECK(last_outcome->kind == LoginOutcomeKind::needs_two_factor);
  service.send_two_factor_code("123456");
  CHECK(http.pending.back().request.body.find("\"code\":\"123456\"") != std::string::npos);
  http.send_reply(2, 200, R"({"type":"form","flow_id":"f1","step_id":"mfa","errors":{"base":"invalid_code"}})");
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK(last_outcome->error.kind == LoginErrorKind::wrong_code);
  CHECK(service.get_login_ha_url() == "http://homeassistant.local:8123");  // kept for the next code
  service.send_two_factor_code("654321");
  CHECK(http.pending.back().request.url == "http://homeassistant.local:8123/auth/login_flow/f1");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a failed login's URL leaves the outgoing allowlist") {
  service.start();
  service.start_login("other.local", "caw", "pw");
  http.send_reply(0, 200, kInitForm);
  http.send_reply(1, 200, R"({"type":"form","flow_id":"f1","step_id":"init","errors":{"base":"invalid_auth"}})");
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK(service.get_login_ha_url().empty());
  service.start_login("unreachable.local", "caw", "pw");
  http.send_failure(2, Error::network_unreachable);
  CHECK(service.get_login_ha_url().empty());
  service.start_login("ftp://other.local", "caw", "pw");  // not a Home Assistant URL
  CHECK(service.get_login_ha_url().empty());
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: reports wrong credentials") {
  service.start_login("homeassistant.local", "caw", "pw");
  http.send_reply(0, 200, kInitForm);
  http.send_reply(1, 200, R"({"type":"form","flow_id":"f1","step_id":"init","errors":{"base":"invalid_auth"}})");
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK(last_outcome->error.kind == LoginErrorKind::wrong_credentials);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: reports an unreachable Home Assistant") {
  service.start_login("homeassistant.local", "caw", "pw");
  http.send_failure(0, Error::network_unreachable);
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK(last_outcome->error.kind == LoginErrorKind::unreachable);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a reply to an older login is dropped") {
  service.start_login("homeassistant.local", "caw", "pw");
  service.start_login("other.local", "caw", "pw");
  http.send_reply(0, 200, kInitForm);
  CHECK(http.pending.size() == 2);
  CHECK_FALSE(last_outcome.has_value());
  CHECK(service.get_login_ha_url() == "http://other.local:8123");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: refreshes a stale token before connecting") {
  write_session(1030);
  service.start();
  CHECK(service.get_status() == HaStatus::connecting);  // not logged_out while the boot refresh runs
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
  CHECK(http.pending[0].request.body.starts_with("grant_type=refresh_token"));
  CHECK(ws.start_count == 0);
  http.send_reply(0, 200, R"({"access_token":"B","expires_in":1800,"token_type":"Bearer"})");
  CHECK(ws.start_count == 1);
  CHECK(store.read_string("tokens").value().find("\"access_token\":\"B\"") != std::string::npos);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a revoked refresh token logs out") {
  write_session(1030);
  service.start();
  http.send_reply(0, 400, R"({"error":"invalid_grant"})");
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(store.read_string("tokens").error() == Error::not_found);
  CHECK(ws.start_count == 0);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: refresh failure retries with backoff") {
  write_session(1030);
  service.start();
  http.send_failure(0, Error::network_unreachable);
  CHECK(service.get_status() == HaStatus::unreachable);
  CHECK(scheduler.get_next_due_ms() == 1000);
  scheduler.advance_ms(1000);
  CHECK(http.pending.size() == 2);
  CHECK(service.get_status() == HaStatus::unreachable);  // the retry's refresh: still unreachable (R43)
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: refresh 403 without invalid_grant keeps the session") {
  write_session(1030);
  service.start();
  http.send_reply(0, 403, "<html>");
  CHECK(service.has_session());
  CHECK(service.get_status() == HaStatus::unreachable);
  CHECK(store.read_string("tokens").has_value());
  CHECK(scheduler.get_next_due_ms() == 1000);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a 401 refreshes once and retries once") {
  write_session(2800);
  service.start();
  std::optional<shared::Result<std::vector<uint8_t>>> first;
  std::optional<shared::Result<std::vector<uint8_t>>> second;
  service.fetch_resource("/api/states", 100, [&](auto bytes) { first = std::move(bytes); });
  service.fetch_resource("/api/config", 100, [&](auto bytes) { second = std::move(bytes); });
  CHECK(http.pending[0].request.bearer_token == "A");
  http.send_reply(0, 401, "");
  http.send_reply(1, 401, "");
  REQUIRE(http.pending.size() == 3);  // one refresh, both wait on it
  CHECK(http.pending[2].request.body.starts_with("grant_type=refresh_token"));
  CHECK(http.pending[2].request.bearer_token.empty());
  http.send_reply(2, 200, R"({"access_token":"B","expires_in":1800,"token_type":"Bearer"})");
  REQUIRE(http.pending.size() == 5);
  CHECK(http.pending[3].request.bearer_token == "B");
  http.send_reply(3, 200, "ok");
  http.send_reply(4, 401, "");
  CHECK(first->value() == std::vector<uint8_t>{'o', 'k'});
  // A second 401 is not refreshed again: with a fresh token it is forbidden (a user who may not; 6c-6's stats).
  CHECK(second->error() == Error::forbidden);
  CHECK(http.pending.size() == 5);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a request before start waits, then refreshes a token about to expire") {
  write_session(1060);
  service.read_stored_session();
  service.fetch_resource("/api/states", 100, [](auto) {});
  CHECK(http.pending.empty());
  service.start();
  REQUIRE(http.pending.size() == 1);  // the connection's and the request's refresh are one
  CHECK(http.pending[0].request.url.ends_with("/auth/token"));
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: erase_session logs out") {
  write_session(2800);
  service.start();
  CHECK(service.erase_session().has_value());
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(store.read_string("tokens").error() == Error::not_found);
  CHECK(store.read_string("login").error() == Error::not_found);
  CHECK(service.get_ha_url().empty());
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: without tokens the saved login fills the form, no session") {
  write_session(2800);
  REQUIRE(store.erase_key("tokens"));
  service.read_stored_session();
  CHECK_FALSE(service.has_session());
  CHECK(service.get_ha_url() == "http://homeassistant.local:8123");
  CHECK(service.get_username() == "caw");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: log lines hold no token") {
  service.start();
  service.start_login("homeassistant.local", "caw", "hunter2-password");
  http.send_reply(0, 200, kInitForm);
  http.send_reply(1, 200, R"({"type":"create_entry","result":"c0de"})");
  http.send_reply(2, 200, R"({"access_token":"access-123","expires_in":1800,"refresh_token":"refresh-456"})");
  clock.advance_s(1800);
  service.fetch_resource("/api/states", 100, [](auto) {});
  http.send_reply(3, 200, R"({"access_token":"access-123","expires_in":1800})");
  clock.advance_s(1800);
  service.fetch_resource("/api/states", 100, [](auto) {});
  http.send_reply(5, 403, "<html>access-123 refresh-456</html>");
  CHECK_FALSE(log_lines.empty());
  for (const std::string& line : log_lines) {
    CHECK(line.find("access-123") == std::string::npos);
    CHECK(line.find("refresh-456") == std::string::npos);
    CHECK(line.find("hunter2-password") == std::string::npos);
  }
}

constexpr const char* kTokenReply = R"({"access_token":"A2","expires_in":1800,"refresh_token":"R2"})";

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a login whose tokens can't be written fails") {
  service.start();
  store.failing_write_key = "tokens";
  send_login_to_exchange("homeassistant.local");
  http.send_reply(2, 200, kTokenReply);
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK_FALSE(service.has_session());
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(ws.start_count == 0);
  CHECK(store.read_string("tokens").error() == Error::not_found);
  CHECK(store.read_string("login").error() == Error::not_found);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a failed write of a new login leaves no old tokens") {
  write_session(2800);
  service.start();
  store.failing_write_key = "tokens";
  send_login_to_exchange("other.local");
  http.send_reply(2, 200, kTokenReply);
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK_FALSE(service.has_session());
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK_FALSE(ws.is_open);
  CHECK(store.read_string("tokens").error() == Error::not_found);
  CHECK(store.read_string("login").error() == Error::not_found);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: old tokens that can't be erased stop a new login before any write") {
  write_session(2800);
  service.start();
  const std::string login = store.read_string("login").value();
  store.is_erase_failing = true;
  send_login_to_exchange("other.local");
  http.send_reply(2, 200, kTokenReply);
  CHECK(last_outcome->kind == LoginOutcomeKind::failed);
  CHECK(store.read_string("login").value() == login);
  CHECK(service.get_ha_url() == "http://homeassistant.local:8123");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a log-out that can't erase empties the tokens and says so") {
  write_session(2800);
  service.start();
  store.is_erase_failing = true;
  log_lines.clear();
  CHECK(service.erase_session().error() == Error::storage_failed);
  CHECK(store.read_string("tokens").value().empty());
  CHECK_FALSE(service.has_session());
  CHECK(service.get_status() == HaStatus::logged_out);
  CHECK(log_lines.size() == 1);
  const size_t start_count = ws.start_count;
  home_assistant::HaService restarted{http, ws, discovery, store, clock, scheduler};  // the next boot, same store
  restarted.read_stored_session();
  CHECK_FALSE(restarted.has_session());  // the emptied tokens are no session
  restarted.start();
  CHECK(restarted.get_status() == HaStatus::logged_out);
  CHECK(ws.start_count == start_count);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a log-out cancels a login still waiting") {
  service.start();
  send_login_to_exchange("homeassistant.local");
  CHECK(service.erase_session().has_value());
  last_outcome.reset();
  http.send_reply(2, 200, kTokenReply);
  CHECK_FALSE(service.has_session());
  CHECK_FALSE(last_outcome.has_value());
  CHECK(store.read_string("tokens").error() == Error::not_found);
  CHECK(store.read_string("login").error() == Error::not_found);
  CHECK(ws.start_count == 0);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a revoked token leaves a login in progress running") {
  write_session(1030);
  service.start();  // request 0: the refresh
  send_login_to_exchange("homeassistant.local");
  http.send_reply(0, 400, R"({"error":"invalid_grant"})");
  CHECK_FALSE(service.has_session());
  http.send_reply(3, 200, kTokenReply);
  CHECK(last_outcome->kind == LoginOutcomeKind::logged_in);
  CHECK(service.has_session());
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a new session's refresh does not wait on the old one") {
  write_session(1030);
  service.start();  // request 0: the refresh, left unanswered
  std::optional<shared::Result<std::vector<uint8_t>>> old_fetch;
  service.fetch_resource("/api/states", 100, [&](auto bytes) { old_fetch = std::move(bytes); });
  CHECK(service.erase_session().has_value());
  REQUIRE(old_fetch.has_value());
  CHECK(old_fetch->error() == Error::auth_rejected);
  send_login_to_exchange("homeassistant.local");
  http.send_reply(3, 200, kTokenReply);
  clock.advance_s(1800);
  std::optional<shared::Result<std::vector<uint8_t>>> new_fetch;
  service.fetch_resource("/api/states", 100, [&](auto bytes) { new_fetch = std::move(bytes); });
  REQUIRE(http.pending.size() == 5);
  CHECK(http.pending[4].request.body.find("refresh_token=R2") != std::string::npos);
  http.send_reply(0, 400, R"({"error":"invalid_grant"})");  // the old session's answer, late
  CHECK(service.has_session());
  CHECK_FALSE(new_fetch.has_value());
  http.send_reply(4, 200, R"({"access_token":"B","expires_in":1800})");
  CHECK(http.pending.back().request.bearer_token == "B");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a refresh whose tokens write fails keeps the stored session") {
  write_session(1030);
  const std::string login = store.read_string("login").value();
  const std::string tokens = store.read_string("tokens").value();
  store.failing_write_key = "tokens";
  service.start();
  log_lines.clear();
  http.send_reply(0, 200, R"({"access_token":"B","expires_in":1800})");
  CHECK(store.read_string("login").value() == login);
  CHECK(store.read_string("tokens").value() == tokens);
  CHECK(service.has_session());
  CHECK(ws.start_count == 1);
  CHECK(log_lines.size() == 2);  // the failed write, then "token refreshed"
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a reply after cancel_login stores no tokens and changes no status") {
  service.start();
  std::vector<HaStatus> statuses;
  service.on_status_changed = [&statuses](HaStatus status) { statuses.push_back(status); };
  service.start_login("homeassistant.local", "caw", "pw");
  http.send_reply(0, 200, kInitForm);
  service.cancel_login();
  CHECK(service.get_login_ha_url().empty());
  http.send_reply(1, 200, R"({"type":"create_entry","result":"c0de"})");
  CHECK(http.pending.size() == 2);  // no code exchange sent
  CHECK_FALSE(last_outcome.has_value());
  CHECK_FALSE(service.has_session());
  CHECK_FALSE(store.read_string("tokens").has_value());
  CHECK(statuses.empty());
  CHECK(service.get_status() == HaStatus::logged_out);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a code exchange answered after cancel_login stores no tokens") {
  send_login_to_exchange("homeassistant.local");
  service.cancel_login();
  http.send_reply(2, 200, R"({"access_token":"A","expires_in":1800,"refresh_token":"R","token_type":"Bearer"})");
  CHECK_FALSE(service.has_session());
  CHECK_FALSE(store.read_string("tokens").has_value());
  CHECK(ws.start_count == 0);
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: an existing session survives cancel_login") {
  write_session(1'000'000);
  service.start();
  ws.open();
  ws.receive(R"({"type":"auth_required"})");
  ws.receive(R"({"type":"auth_ok"})");
  REQUIRE(service.get_status() == HaStatus::connected);
  service.cancel_login();
  CHECK(service.has_session());
  CHECK(service.get_status() == HaStatus::connected);
  CHECK(store.read_string("tokens").has_value());
  CHECK(service.get_ha_url() == "http://homeassistant.local:8123");
}

TEST_CASE_FIXTURE(LoginFixture, "ha_service_login: a new login after failed retries says connecting") {
  write_session(2800);
  service.start();
  ws.refuse(502);
  scheduler.advance_ms(1000);
  CHECK(service.get_status() == HaStatus::unreachable);  // a retry
  send_login_to_exchange("homeassistant.local");
  http.send_reply(http.pending.size() - 1, 200,
                  R"({"access_token":"B","expires_in":1800,"refresh_token":"R2","token_type":"Bearer"})");
  REQUIRE(last_outcome.has_value());
  CHECK(last_outcome->kind == LoginOutcomeKind::logged_in);
  CHECK(service.get_status() == HaStatus::connecting);
}
