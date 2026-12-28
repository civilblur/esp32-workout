// make_ha_view, to_ha_status_text, make_ha_row_value (home_assistant/ui/ha_view.h): what the Home Assistant page and
// its Settings row show, from a real HaService on the fakes.
#include "home_assistant/ui/ha_view.h"

#include <doctest/doctest.h>

#include <string>

#include "fakes/fake_clock.h"
#include "fakes/fake_ha_discovery.h"
#include "fakes/fake_ha_http_client.h"
#include "fakes/fake_scheduler.h"
#include "fakes/fake_ws_client.h"
#include "fakes/memory_kv_store.h"
#include "home_assistant/model/ha_session.h"

using home_assistant::FindState;
using home_assistant::HaEntry;
using home_assistant::HaStatus;
using home_assistant::HaView;
using home_assistant::LoginErrorKind;
using home_assistant::LoginOutcome;
using home_assistant::LoginOutcomeKind;
using home_assistant::make_ha_view;
using shared::Error;

namespace {

struct ViewFixture {
  FakeHaHttpClient http;
  FakeWsClient ws;
  FakeHaDiscovery discovery;
  MemoryKvStore store;
  FakeClock clock;
  FakeScheduler scheduler;
  home_assistant::HaService service{http, ws, discovery, store, clock, scheduler};

  ViewFixture() { clock.unix_s = 1000; }

  // A stored session, read as at boot.
  void read_session() {
    const home_assistant::HaSession session{"http://192.168.1.20:8123", "anna", "A", "R", 1'000'000};
    REQUIRE(store.write_string("login", home_assistant::encode_login_record(session)).has_value());
    REQUIRE(store.write_string("tokens", home_assistant::encode_token_record(session)).has_value());
    service.read_stored_session();
  }

  // Connected: the socket's auth answered.
  void connect() {
    read_session();
    service.start();
    ws.open();
    ws.receive(R"({"type":"auth_required"})");
    ws.receive(R"({"type":"auth_ok"})");
    REQUIRE(service.get_status() == HaStatus::connected);
  }
};

LoginOutcome make_failure(Error error, const char* error_code = "") {
  return {LoginOutcomeKind::failed, home_assistant::make_login_error(error, error_code)};
}

HaEntry make_filled() {
  return {.url = "http://192.168.1.20:8123", .username = "anna", .has_password = true};
}

}  // namespace

TEST_CASE_FIXTURE(ViewFixture, "ha_view: logged out is the empty login form") {
  const HaView view = make_ha_view(service, nullptr);
  CHECK(view.mode == HaView::Mode::form);
  CHECK(view.status == HaStatus::logged_out);
  CHECK(view.url.empty());
  CHECK(view.error.empty());
  CHECK(view.can_find);
  CHECK_FALSE(view.can_log_in);
  CHECK(view.log_in_text == "Log in");
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: LOG IN is ready once URL, user name and password are typed") {
  CHECK(make_ha_view(service, nullptr, make_filled()).can_log_in);
  HaEntry no_password = make_filled();
  no_password.has_password = false;
  CHECK_FALSE(make_ha_view(service, nullptr, no_password).can_log_in);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a login on its way takes no tap and says Logging in") {
  HaEntry entry = make_filled();
  entry.is_waiting = true;
  const HaView view = make_ha_view(service, nullptr, entry);
  CHECK(view.is_busy);
  CHECK_FALSE(view.can_log_in);
  CHECK_FALSE(view.can_find);
  CHECK(view.log_in_text == "Logging in…");
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: FIND searching, then nothing found, under URL") {
  HaEntry entry;
  entry.find = FindState::searching;
  HaView view = make_ha_view(service, nullptr, entry);
  CHECK(view.url_hint == "Searching…");
  CHECK_FALSE(view.can_find);
  entry.find = FindState::not_found;
  view = make_ha_view(service, nullptr, entry);
  CHECK(view.url_hint == "No Home Assistant found. Type its URL");
  CHECK(view.can_find);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a two-factor answer is the code step") {
  const LoginOutcome outcome{LoginOutcomeKind::needs_two_factor};
  const HaView view = make_ha_view(service, &outcome);
  CHECK(view.mode == HaView::Mode::two_factor);
  CHECK(view.code_line == "From your authenticator app");
  CHECK(view.error.empty());
  CHECK_FALSE(view.can_verify);
  HaEntry entry;
  entry.code = "417";
  CHECK(make_ha_view(service, &outcome, entry).can_verify);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a wrong code stays on the code step, in warn") {
  const LoginOutcome outcome = make_failure(Error::auth_rejected, "invalid_code");
  const HaView view = make_ha_view(service, &outcome);
  CHECK(view.mode == HaView::Mode::two_factor);
  CHECK(view.error == "Wrong code");
  CHECK(view.code_line == "Wrong code");
  CHECK(view.error_place == HaView::ErrorPlace::code);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: invalid_auth reads Wrong user name or password, under the credentials") {
  const LoginOutcome outcome = make_failure(Error::auth_rejected, "invalid_auth");
  const HaView view = make_ha_view(service, &outcome, make_filled());
  CHECK(view.mode == HaView::Mode::form);
  CHECK(view.error == "Wrong user name or password");
  CHECK(view.error_place == HaView::ErrorPlace::credentials);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: URL errors go under URL") {
  LoginOutcome outcome = make_failure(Error::network_unreachable);
  HaView view = make_ha_view(service, &outcome);
  CHECK(view.error == "Can't reach Home Assistant");
  CHECK(view.error_place == HaView::ErrorPlace::url);
  outcome = make_failure(Error::tls_rejected);
  view = make_ha_view(service, &outcome);
  CHECK(view.error == "Home Assistant's certificate isn't trusted");
  CHECK(view.error_place == HaView::ErrorPlace::url);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: the other refusals read as the spec's words") {
  LoginOutcome outcome = make_failure(Error::remote_rejected, "user_not_allowed");
  CHECK(make_ha_view(service, &outcome).error == "User isn't allowed to log in");
  outcome = make_failure(Error::remote_rejected, "login_expired");
  CHECK(make_ha_view(service, &outcome).error == "Login took too long. Try again");
  outcome = make_failure(Error::remote_rejected, "odd_reason");
  CHECK(make_ha_view(service, &outcome).error == "Home Assistant refused the login: odd_reason");
  CHECK(make_ha_view(service, &outcome).error_place == HaView::ErrorPlace::form);
  outcome = make_failure(Error::storage_failed);
  CHECK(make_ha_view(service, &outcome).error == "Login not saved. Try again");
  outcome = make_failure(Error::remote_rejected);  // no code from Home Assistant: no internal error name
  CHECK(make_ha_view(service, &outcome).error == "Login failed. Try again");
  CHECK(make_ha_view(service, &outcome).error_place == HaView::ErrorPlace::form);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: an error waits while a new login is on its way") {
  const LoginOutcome outcome = make_failure(Error::auth_rejected, "invalid_auth");
  HaEntry entry = make_filled();
  entry.is_waiting = true;
  const HaView view = make_ha_view(service, &outcome, entry);
  CHECK(view.error.empty());
  CHECK(view.error_place == HaView::ErrorPlace::none);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a log-out that could not erase the login says so in a plain note at the top") {
  HaEntry entry;
  entry.has_erase_failed = true;
  const HaView view = make_ha_view(service, nullptr, entry);
  CHECK(view.mode == HaView::Mode::form);
  CHECK(view.error == "Logged out. The saved login couldn't be erased");
  CHECK(view.error_place == HaView::ErrorPlace::top);  // not under PASSWORD, not warn
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a session is the logged-in page with its URL, user and status") {
  connect();
  const HaView view = make_ha_view(service, nullptr);
  CHECK(view.mode == HaView::Mode::logged_in);
  CHECK(view.url == "http://192.168.1.20:8123");
  CHECK(view.username == "anna");
  CHECK(view.status_text == "Connected");
  CHECK_FALSE(view.is_status_warn);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: refused stats say an administrator is needed, only while logged in") {
  connect();
  CHECK(make_ha_view(service, nullptr).stats_note.empty());
  const HaView view = make_ha_view(service, nullptr, {}, true);
  CHECK(view.stats_note == "Stats in Home Assistant need an administrator user");
  CHECK(make_ha_view(service, nullptr, {}, true).mode == HaView::Mode::logged_in);
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: refused stats say nothing on the login form") {
  CHECK(make_ha_view(service, nullptr, {}, true).stats_note.empty());
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: a session not yet started reads Connecting, not Not logged in") {
  read_session();
  const HaView view = make_ha_view(service, nullptr);
  CHECK(view.mode == HaView::Mode::logged_in);
  CHECK(view.status_text == "Connecting");
}

TEST_CASE("ha_view: to_ha_status_text names each status") {
  CHECK(home_assistant::to_ha_status_text(HaStatus::unreachable) == "Unreachable");
  CHECK(home_assistant::to_ha_status_text(HaStatus::connected) == "Connected");
  CHECK(home_assistant::to_ha_status_text(HaStatus::connecting) == "Connecting");
  CHECK(home_assistant::to_ha_status_text(HaStatus::logged_out) == "Not logged in");
}

TEST_CASE_FIXTURE(ViewFixture, "ha_view: the Settings row reads Not logged in, the host, or the status") {
  CHECK(home_assistant::make_ha_row_value(service).text == "Not logged in");
  connect();
  home_assistant::HaRowValue row = home_assistant::make_ha_row_value(service);
  CHECK(row.text == "192.168.1.20");
  CHECK_FALSE(row.is_warn);
  ws.close(0);  // dropped: unreachable, backing off
  row = home_assistant::make_ha_row_value(service);
  CHECK(row.text == "Unreachable");
  CHECK(row.is_warn);
}
