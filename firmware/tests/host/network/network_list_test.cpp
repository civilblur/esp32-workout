#include "network/model/network_list.h"

#include <doctest/doctest.h>

TEST_CASE("make_network_list dedupes, drops hidden, sorts by signal") {
  auto list = network::make_network_list({{"A", -80, true}, {"", -40, true}, {"B", -50, false}, {"A", -60, true}});
  REQUIRE(list.size() == 2);
  CHECK(list[0].ssid == "B");
  CHECK(list[1].ssid == "A");
  CHECK(list[1].rssi_dbm == -60);
}

TEST_CASE("to_signal_level buckets rssi") {
  CHECK(network::to_signal_level(-60) == network::SignalLevel::strong);
  CHECK(network::to_signal_level(-61) == network::SignalLevel::fair);
  CHECK(network::to_signal_level(-76) == network::SignalLevel::weak);
}

TEST_CASE("enterprise networks are listed as needing a login") {
  const auto list = network::make_network_list(
      {{"Hemma", -50, true}, {"Kontoret", -40, true, 1, network::Usability::needs_enterprise_login}});
  REQUIRE(list.size() == 2);
  CHECK(list[0].ssid == "Kontoret");
  CHECK(list[0].usability == network::Usability::needs_enterprise_login);
  CHECK(list[1].usability == network::Usability::usable);
}
