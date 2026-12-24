#include "network/model/wifi_link.h"

#include <doctest/doctest.h>

using network::DisconnectReason;
using network::WifiDisconnected;

TEST_CASE("apply_wifi_event reports wrong password on first auth failure") {
  auto link = network::apply_wifi_event({}, network::WifiJoinStarted{"Home"});
  link = network::apply_wifi_event(link, WifiDisconnected{DisconnectReason::auth_failed});
  CHECK(link.status == network::WifiStatus::wrong_password);
  CHECK_FALSE(network::can_retry_join(link));
}

TEST_CASE("is_join_failed only for a join that ran out of attempts, not a wrong password") {
  auto link = network::apply_wifi_event({}, network::WifiJoinStarted{"Home"});
  CHECK_FALSE(network::is_join_failed(link));
  link.status = network::WifiStatus::unreachable;
  CHECK(network::is_join_failed(link));
  link.status = network::WifiStatus::wrong_password;
  CHECK_FALSE(network::is_join_failed(link));
  link.status = network::WifiStatus::off;
  CHECK_FALSE(network::is_join_failed(link));
}

TEST_CASE("apply_wifi_event treats auth failure after a connection as a drop") {
  auto link = network::apply_wifi_event({}, network::WifiJoinStarted{"Home"});
  link = network::apply_wifi_event(link, network::WifiConnected{});
  link = network::apply_wifi_event(link, WifiDisconnected{DisconnectReason::auth_failed});
  CHECK(link.status == network::WifiStatus::joining);
  CHECK(link.attempt_count == 1);
}

TEST_CASE("apply_wifi_event keeps an auto-join round's failures across joins") {
  auto link = network::apply_wifi_event({}, network::WifiJoinStarted{"Home"});
  link = network::apply_wifi_event(link, WifiDisconnected{DisconnectReason::auth_failed});
  link = network::apply_wifi_event(link, network::WifiRoundFailed{5});
  CHECK(link.status == network::WifiStatus::unreachable);
  link = network::apply_wifi_event(link, network::WifiJoinStarted{"Cabin", 5});
  CHECK(link.status == network::WifiStatus::unreachable);
  CHECK(link.ssid == "Cabin");
}

TEST_CASE("apply_wifi_event becomes unreachable after five drops") {
  auto link = network::apply_wifi_event({}, network::WifiJoinStarted{"Home"});
  for (int i = 0; i < 5; ++i) {
    link = network::apply_wifi_event(link, WifiDisconnected{DisconnectReason::other});
  }
  CHECK(link.status == network::WifiStatus::unreachable);
  CHECK(network::can_retry_join(link));
}
