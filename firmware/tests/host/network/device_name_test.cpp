#include "network/model/device_name.h"

#include <doctest/doctest.h>

TEST_CASE("make_default_device_name adds the board's id") {
  CHECK(network::make_default_device_name("7F3A") == "SIBYL-7F3A");
}

TEST_CASE("make_device_name keeps what a hostname allows") {
  CHECK(network::make_device_name("Kitchen display") == "Kitchen-display");
  CHECK(network::make_device_name(" -nerv_01!- ") == "nerv-01");
  CHECK(network::make_device_name("!!!").empty());
  CHECK(network::make_device_name(std::string(40, 'a')).size() == network::kDeviceNameMaxLength);
}
