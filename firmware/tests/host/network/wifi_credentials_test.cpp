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

TEST_CASE("is_wpa_password: 8-63 bytes or 64 hex digits") {
  CHECK_FALSE(network::is_wpa_password(""));
  CHECK_FALSE(network::is_wpa_password(std::string(7, 'a')));
  CHECK_FALSE(network::is_wpa_password(std::string(65, 'a')));
  CHECK_FALSE(network::is_wpa_password(std::string(64, 'z')));
  CHECK(network::is_wpa_password(std::string(8, 'a')));
  CHECK(network::is_wpa_password(std::string(63, 'z')));
  CHECK(network::is_wpa_password(std::string(64, 'f')));
}

// WPA counts bytes, not characters: "å" is two.
TEST_CASE("is_wpa_password counts a multibyte password in bytes") {
  CHECK(network::is_wpa_password("\u00e5\u00e5\u00e5\u00e5"));        // 8 bytes, 4 characters
  CHECK_FALSE(network::is_wpa_password("\u00e5\u00e5\u00e5a"));         // 7 bytes, 4 characters
  std::string long_password;
  for (int i = 0; i < 31; ++i) long_password += "\u00e5";
  CHECK(network::is_wpa_password(long_password + "a"));                   // 63 bytes
  CHECK_FALSE(network::is_wpa_password(long_password + "\u00e5"));        // 64 bytes, not hex
  for (int i = 31; i < 63; ++i) long_password += "\u00e5";
  CHECK_FALSE(network::is_wpa_password(long_password));                   // 63 characters, 126 bytes
}
