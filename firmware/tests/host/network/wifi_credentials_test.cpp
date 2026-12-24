#include "network/model/wifi_credentials.h"

#include <doctest/doctest.h>

#include <string>

TEST_CASE("make_wifi_credentials enforces WPA lengths") {
  CHECK(network::make_wifi_credentials("Home", "").has_value());
  CHECK(network::make_wifi_credentials("Home", "12345678").has_value());
  CHECK(network::make_wifi_credentials("Home", "1234567").error() == shared::Error::input_invalid);
  CHECK(network::make_wifi_credentials("", "12345678").error() == shared::Error::input_invalid);
  CHECK(network::make_wifi_credentials(std::string(33, 'a'), "").error() == shared::Error::input_invalid);
  CHECK(network::make_wifi_credentials("Home", std::string(64, 'f')).has_value());
  CHECK(network::make_wifi_credentials("Home", std::string(64, 'z')).error() == shared::Error::input_invalid);
}
