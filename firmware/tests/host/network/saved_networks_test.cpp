#include "network/model/saved_networks.h"

#include <doctest/doctest.h>

using network::SavedNetworks;

TEST_CASE("apply_network_joined moves the network to the front and keeps five") {
  SavedNetworks saved{{"A", "a"}, {"B", "b"}, {"C", "c"}, {"D", "d"}, {"E", "e"}};
  saved = network::apply_network_joined(saved, {"C", "new"});
  CHECK(saved.front() == network::WifiCredentials{"C", "new"});
  CHECK(saved.size() == 5);
  saved = network::apply_network_joined(saved, {"F", "f"});
  CHECK(saved.size() == 5);
  CHECK(saved.front().ssid == "F");
  CHECK(saved.back().ssid == "D");
}

TEST_CASE("encode_saved_networks round-trips through parse_saved_networks") {
  const SavedNetworks saved{{"Home \"5G\"", "pass\\word"}, {"Guest", ""}};
  CHECK(network::parse_saved_networks(network::encode_saved_networks(saved)).value() == saved);
  CHECK(network::encode_saved_networks({{"Hemma", "demo1234"}}) ==
        R"({"v":1,"networks":[{"ssid":"Hemma","password":"demo1234"}]})");
  CHECK(network::parse_saved_networks("{}").error() == shared::Error::protocol_invalid);
  CHECK(network::parse_saved_networks("[]").error() == shared::Error::protocol_invalid);
  CHECK(network::parse_saved_networks(R"({"v":1})").error() == shared::Error::protocol_invalid);
  CHECK(network::parse_saved_networks(R"({"v":2,"networks":[]})").error() == shared::Error::newer_format);
}

TEST_CASE("parse_saved_networks skips what a write would refuse and keeps five") {
  const std::string long_ssid(33, 'a');
  const std::string text = R"({"v":1,"networks":[{"ssid":""},{"ssid":")" + long_ssid +
                           R"("},{"ssid":"A","password":"a"},{"ssid":"A","password":"b"},{"ssid":"B"},{"ssid":"C"},)"
                           R"({"ssid":"D"},{"ssid":"E"},{"ssid":"F"}]})";
  const auto saved = network::parse_saved_networks(text);
  REQUIRE(saved.has_value());
  REQUIRE(saved->size() == 5);
  CHECK(saved->front() == network::WifiCredentials{"A", "a"});
  CHECK(saved->back().ssid == "E");
}

TEST_CASE("is_valid_saved_networks follows the limits of the read") {
  CHECK(network::is_valid_saved_networks({{"A", ""}, {"B", std::string(64, 'x')}}));
  CHECK_FALSE(network::is_valid_saved_networks({{"A", std::string(65, 'x')}}));
  CHECK_FALSE(network::is_valid_saved_networks({{std::string(33, 'a'), ""}}));
  CHECK_FALSE(network::is_valid_saved_networks({{"", ""}}));
  CHECK_FALSE(network::is_valid_saved_networks({{"A", ""}, {"A", "x"}}));
  CHECK_FALSE(network::is_valid_saved_networks({{"A", ""}, {"B", ""}, {"C", ""}, {"D", ""}, {"E", ""}, {"F", ""}}));
}

TEST_CASE("make_join_order takes saved networks found, strongest first, without skipped ones") {
  const SavedNetworks saved{{"Home", "h"}, {"Cabin", "c"}, {"Office", "o"}};
  auto order = network::make_join_order(saved, {{"Home", -70, true}, {"Cabin", -50, true}, {"Cafe", -40, false}}, {});
  REQUIRE(order.size() == 2);
  CHECK(order[0].ssid == "Cabin");
  CHECK(order[1].ssid == "Home");
  order = network::make_join_order(saved, {{"Home", -70, true}, {"", -60, true}}, {"Cabin"});
  REQUIRE(order.size() == 2);  // a hidden network: the saved ones not found follow
  CHECK(order[1].ssid == "Office");
}
