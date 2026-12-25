#pragma once
// The server address as the owner types it. Plain HTTP only (the LAN, or Tailscale from outside): https:// is refused.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace server_sync {

inline constexpr int32_t kDefaultServerPort = 8787;

struct ServerAddress {
  std::string host;  // lower-case letters, digits, "." and "-"
  int32_t port = kDefaultServerPort;

  bool operator==(const ServerAddress&) const = default;
};

// "host" or "host:port", with an optional "http://" and one trailing "/"; spaces around it are ignored.
std::optional<ServerAddress> parse_server_address(std::string_view typed);

std::string to_base_url(const ServerAddress& address);    // "http://192.168.8.178:8787"
std::string to_shown_text(const ServerAddress& address);  // "192.168.8.178:8787"

}  // namespace server_sync
