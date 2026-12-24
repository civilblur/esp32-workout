#include "network/model/wifi_credentials.h"

#include <algorithm>
#include <cctype>

namespace network {

bool is_wpa_password(std::string_view password) {
  const bool is_hex_key = password.size() == kMaxPasswordBytes &&
                          std::ranges::all_of(password, [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
  return (password.size() >= 8 && password.size() <= 63) || is_hex_key;
}

shared::Result<WifiCredentials> make_wifi_credentials(std::string_view ssid, std::string_view password) {
  const bool is_ssid_valid = !ssid.empty() && ssid.size() <= kMaxSsidBytes;
  if (!is_ssid_valid || !(password.empty() || is_wpa_password(password))) {
    return std::unexpected(shared::Error::input_invalid);
  }
  return WifiCredentials{std::string{ssid}, std::string{password}};
}

bool is_storable(const WifiCredentials& credentials) {
  return !credentials.ssid.empty() && credentials.ssid.size() <= kMaxSsidBytes &&
         credentials.password.size() <= kMaxPasswordBytes;
}

}  // namespace network
