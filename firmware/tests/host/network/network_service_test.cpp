#include "network/service/network_service.h"

#include <doctest/doctest.h>

#include "fakes/fake_scheduler.h"
#include "fakes/fake_wifi_radio.h"
#include "fakes/memory_kv_store.h"

using network::DisconnectReason;
using network::JoinResult;
using network::WifiDisconnected;
using network::WifiStatus;

namespace {

// A MemoryKvStore whose writes fail on demand.
class SwitchStore final : public shared::KvStore {
 public:
  MemoryKvStore inner;
  bool is_write_failing = false;
  shared::Result<std::string> read_string(std::string_view key) const override { return inner.read_string(key); }
  shared::Result<void> write_string(std::string_view key, std::string_view value) override {
    if (is_write_failing) return std::unexpected(shared::Error::storage_failed);
    return inner.write_string(key, value);
  }
  shared::Result<void> erase_key(std::string_view key) override { return inner.erase_key(key); }
  shared::Result<void> erase_all_keys() override { return inner.erase_all_keys(); }
};

struct NetworkFixture {
  FakeWifiRadio radio;
  SwitchStore store;
  FakeScheduler scheduler;
  network::NetworkService service{radio, store, scheduler};
  std::vector<JoinResult> join_results;

  NetworkFixture() { service.on_join_done = [this](JoinResult result) { join_results.push_back(result); }; }

  void write_saved(const network::SavedNetworks& saved) {
    (void)store.inner.write_string("wifi", network::encode_saved_networks(saved));
  }
  network::SavedNetworks read_saved() const {
    return network::parse_saved_networks(store.inner.read_string("wifi").value_or("{\"v\":1,\"networks\":[]}")).value();
  }
};

}  // namespace

TEST_CASE("network service scans before joining the saved network") {
  NetworkFixture f;
  f.write_saved({{"Home", "12345678"}});
  f.service.start();
  CHECK(f.radio.scan_count == 1);
  CHECK(f.radio.joined.empty());
  CHECK(f.service.get_link().status == WifiStatus::joining);
  f.radio.on_scan_done({{"Home", -60, true}});
  REQUIRE(f.radio.joined.size() == 1);
  CHECK(f.radio.joined.back().password == "12345678");
}

TEST_CASE("network service with nothing saved stays without credentials") {
  NetworkFixture f;
  f.service.start();
  CHECK(f.radio.scan_count == 0);
  CHECK_FALSE(f.service.has_credentials());
  CHECK(f.service.get_link().status == WifiStatus::no_credentials);
  CHECK(f.service.get_current_ssid().empty());
}

TEST_CASE("network service joins the strongest saved network and tries the next after a wrong password") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}, {"Cabin", "cabin-pass"}});
  f.service.start();
  f.radio.on_scan_done({{"Home", -70, true}, {"Cabin", -50, true}, {"Cafe", -40, false}});
  REQUIRE(f.radio.joined.size() == 1);
  CHECK(f.radio.joined.back().ssid == "Cabin");
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::auth_failed});
  REQUIRE(f.radio.joined.size() == 2);
  CHECK(f.radio.joined.back().ssid == "Home");
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.read_saved().front().ssid == "Home");
  CHECK(f.service.get_current_ssid() == "Home");
  CHECK(f.join_results.empty());  // auto-join reports no join result
}

TEST_CASE("network service rescans with backoff when no saved network is found") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}});
  f.service.start();
  f.radio.on_scan_done({{"Cafe", -40, false}});
  CHECK(f.radio.joined.empty());
  f.scheduler.advance_ms(999);
  CHECK(f.radio.scan_count == 1);
  f.scheduler.advance_ms(1);
  CHECK(f.radio.scan_count == 2);
  f.radio.on_scan_done({});
  f.scheduler.advance_ms(1999);
  CHECK(f.radio.scan_count == 2);
  f.scheduler.advance_ms(1);
  CHECK(f.radio.scan_count == 3);
}

TEST_CASE("network service keeps retrying a saved network after an auth failure (a router rebooting)") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}});
  f.service.start();
  f.radio.on_scan_done({{"Home", -60, true}});
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::auth_failed});
  f.scheduler.advance_ms(1000);  // the next round, after the backoff
  f.radio.on_scan_done({{"Home", -60, true}});
  REQUIRE(f.radio.joined.size() == 2);
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.service.get_link().status == WifiStatus::connected);
}

TEST_CASE("network service saves a manual join only after connecting, newest first") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}});
  f.service.start();
  f.service.start_join({"Cabin", "12345678"});
  CHECK(f.read_saved().size() == 1);
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.read_saved() == network::SavedNetworks{{"Cabin", "12345678"}, {"Home", "home-pass"}});
  CHECK(f.join_results == std::vector<JoinResult>{JoinResult::connected});
}

TEST_CASE("wrong password on a first join reports wrong_password once") {
  NetworkFixture f;
  f.service.start_join({"Home", "12345678"});
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::auth_failed});
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::auth_failed});  // a late repeat
  CHECK(f.join_results == std::vector<JoinResult>{JoinResult::wrong_password});
  CHECK(f.service.get_link().status == WifiStatus::wrong_password);
  CHECK(f.scheduler.get_pending_count() == 0);  // nothing saved to go back to, no retry
  CHECK(f.store.inner.get_write_count() == 0);
}

TEST_CASE("a manual join that fails five times reports failed, with the backoff between attempts") {
  NetworkFixture f;
  f.service.start_join({"Home", "12345678"});
  for (int attempt = 1; attempt < 5; ++attempt) {
    f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::other});
    CHECK(f.join_results.empty());
    f.scheduler.advance_ms(1000u << (attempt - 1));
    CHECK(static_cast<int>(f.radio.joined.size()) == attempt + 1);
  }
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::other});
  CHECK(f.join_results == std::vector<JoinResult>{JoinResult::failed});
  CHECK(f.service.get_link().status == WifiStatus::unreachable);
  f.scheduler.advance_ms(60000);
  CHECK(f.radio.joined.size() == 5);  // no more attempts
}

TEST_CASE("a failed change of network rejoins the old one") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}});
  f.service.start();
  f.radio.on_scan_done({{"Home", -60, true}});
  f.radio.on_wifi_event(network::WifiConnected{});
  f.service.start_join({"Cabin", "wrong-pass"});
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::auth_failed});
  CHECK(f.join_results == std::vector<JoinResult>{JoinResult::wrong_password});
  CHECK(f.read_saved() == network::SavedNetworks{{"Home", "home-pass"}});
  f.scheduler.advance_ms(1000);
  CHECK(f.radio.scan_count == 2);
  f.radio.on_scan_done({{"Home", -60, true}, {"Cabin", -50, true}});
  REQUIRE(f.radio.joined.size() == 3);
  CHECK(f.radio.joined.back() == network::WifiCredentials{"Home", "home-pass"});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.service.get_current_ssid() == "Home");
  CHECK(f.join_results.size() == 1);
}

TEST_CASE("network service rescans after a drop and rejoins") {
  NetworkFixture f;
  f.service.start_join({"Home", "12345678"});
  f.radio.on_wifi_event(network::WifiConnected{});
  f.radio.on_wifi_event(WifiDisconnected{DisconnectReason::other});
  f.scheduler.advance_ms(999);
  CHECK(f.radio.scan_count == 0);
  f.scheduler.advance_ms(1);
  CHECK(f.radio.scan_count == 1);
  f.radio.on_scan_done({{"Home", -60, true}});
  CHECK(f.radio.joined.size() == 2);
}

TEST_CASE("network service leaves a forgotten connected network and auto-joins the next saved one") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}, {"Cabin", "cabin-pass"}});
  f.service.start();
  f.radio.on_scan_done({{"Home", -50, true}, {"Cabin", -70, true}});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.service.erase_saved_network("Home").has_value());
  CHECK(f.radio.stop_count == 1);
  CHECK(f.service.get_link().status == WifiStatus::joining);
  CHECK(f.read_saved() == network::SavedNetworks{{"Cabin", "cabin-pass"}});
  f.scheduler.advance_ms(1000);
  f.radio.on_scan_done({{"Home", -50, true}, {"Cabin", -70, true}});
  REQUIRE(f.radio.joined.size() == 2);
  CHECK(f.radio.joined.back().ssid == "Cabin");
}

TEST_CASE("network service has no credentials after forgetting the last, connected network") {
  NetworkFixture f;
  f.service.start_join({"Home", "home-pass"});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.service.erase_saved_network("Home").has_value());
  CHECK(f.radio.stop_count == 1);
  CHECK(f.service.get_link().status == WifiStatus::no_credentials);
  CHECK(f.scheduler.get_pending_count() == 0);
}

TEST_CASE("network service keeps the stored list when forgetting fails to write") {
  NetworkFixture f;
  f.write_saved({{"Home", "home-pass"}, {"Cabin", "cabin-pass"}});
  f.service.start();
  f.store.is_write_failing = true;
  CHECK_FALSE(f.service.erase_saved_network("Home").has_value());
  CHECK(f.read_saved().size() == 2);
  f.store.is_write_failing = false;
  CHECK(f.service.erase_saved_network("Cabin").has_value());
  CHECK(f.service.get_saved_ssids().empty());
}

TEST_CASE("networks and passwords are one stored value") {
  NetworkFixture f;
  f.service.start_join({"Hemma", "demo1234"});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.store.inner.read_string("wifi").value() ==
        R"({"v":1,"networks":[{"ssid":"Hemma","password":"demo1234"}]})");
  CHECK(f.store.inner.read_string("passwords").error() == shared::Error::not_found);
  CHECK(f.store.inner.read_string("networks").error() == shared::Error::not_found);
  CHECK(f.store.inner.get_write_count() == 1);
}

TEST_CASE("network service keeps a joined network for this run when it can't be written") {
  NetworkFixture f;
  f.store.is_write_failing = true;
  f.service.start_join({"Home", "home-pass"});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.service.has_credentials());
  CHECK(f.service.get_saved_ssids() == std::vector<std::string>{"Home"});
}

TEST_CASE("network service with a newer stored format starts with none and never writes over it") {
  NetworkFixture f;
  const std::string newer = R"({"v":2,"networks":[{"ssid":"Hemma","password":"x"}]})";
  (void)f.store.inner.write_string("wifi", newer);
  f.service.start();
  CHECK_FALSE(f.service.has_credentials());
  f.service.start_join({"Home", "home-pass"});
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.store.inner.read_string("wifi").value() == newer);
  CHECK(f.service.get_link().status == WifiStatus::connected);
}

TEST_CASE("a scan already in flight answers a second start_scan") {
  NetworkFixture f;
  f.service.start_scan();
  f.service.start_scan();
  CHECK(f.radio.scan_count == 1);
  std::vector<network::AccessPoint> seen;
  f.service.on_scan_done = [&](std::vector<network::AccessPoint> list) { seen = std::move(list); };
  f.radio.on_scan_done({{"A", -80, true}, {"B", -40, true}});
  REQUIRE(seen.size() == 2);
  CHECK(seen[0].ssid == "B");
  f.service.start_scan();
  CHECK(f.radio.scan_count == 2);
}

TEST_CASE("a join the user starts during an auto-join leaves it first: its late auth failure is never the user's wrong password") {
  NetworkFixture f;
  f.write_saved({{"Hemma", "demo1234"}});
  f.service.start();
  f.radio.on_scan_done({{"Hemma", -60, true}, {"Grannen", -70, true}});
  REQUIRE(f.radio.joined.size() == 1);  // the auto-join of the saved network is on its way
  CHECK(f.radio.stop_count == 0);
  f.service.start_join({"Grannen", "rätt-lösen"});
  // The radio drops a left join's answers (WifiRadio::stop_join), so nothing from the auto-join reaches the user's join.
  CHECK(f.radio.stop_count == 1);
  REQUIRE(f.radio.joined.size() == 2);
  CHECK(f.radio.joined.back().ssid == "Grannen");
  f.radio.on_wifi_event(network::WifiConnected{});
  CHECK(f.join_results == std::vector<JoinResult>{JoinResult::connected});
}

TEST_CASE("a join from a settled link leaves nothing") {
  NetworkFixture f;
  f.service.start_join({"Hemma", "demo1234"});
  CHECK(f.radio.stop_count == 0);  // no_credentials: no join on its way
}
