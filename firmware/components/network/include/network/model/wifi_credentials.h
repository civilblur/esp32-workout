#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace network {

inline constexpr size_t kMaxSsidBytes = 32;
inline constexpr size_t kMaxPasswordBytes = 64;

struct WifiCredentials {
  std::string ssid;
  std::string password;

  bool operator==(const WifiCredentials&) const = default;
};

// A WPA password as the radio takes it: 8–63 bytes, or exactly 64 hex digits (bytes, not characters).
bool is_wpa_password(std::string_view password);

// ssid 1–32 bytes; password empty (open) or 8–63 bytes or exactly 64 hex chars; else input_invalid.
shared::Result<WifiCredentials> make_wifi_credentials(std::string_view ssid, std::string_view password);

// What the store keeps: ssid 1–32 bytes, password at most 64 bytes. Looser than make_wifi_credentials on purpose: a
// network that joined once stays readable.
bool is_storable(const WifiCredentials& credentials);

}  // namespace network
