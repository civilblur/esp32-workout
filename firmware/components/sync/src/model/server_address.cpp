#include "sync/model/server_address.h"

#include <charconv>

namespace server_sync {
namespace {

constexpr size_t kMaxHostLength = 253;
constexpr int32_t kMaxPort = 65535;
constexpr std::string_view kScheme = "http://";
constexpr std::string_view kSpaces = " \t\r\n";

// ASCII only: the locale must not decide what a host is.
char to_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool is_host_char(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-'; }

std::optional<int32_t> parse_port(std::string_view text) {
  int32_t port = 0;
  const char* const end = text.data() + text.size();
  const auto [parsed_to, error] = std::from_chars(text.data(), end, port);
  if (error != std::errc{} || parsed_to != end || port < 1 || port > kMaxPort) return std::nullopt;
  return port;
}

}  // namespace

std::optional<ServerAddress> parse_server_address(std::string_view typed) {
  const size_t first = typed.find_first_not_of(kSpaces);
  if (first == std::string_view::npos) return std::nullopt;
  std::string text;
  for (const char c : typed.substr(first, typed.find_last_not_of(kSpaces) - first + 1)) text += to_lower(c);

  std::string_view rest = text;
  if (rest.starts_with(kScheme)) rest.remove_prefix(kScheme.size());
  if (rest.ends_with('/')) rest.remove_suffix(1);

  ServerAddress address;
  const size_t colon = rest.find(':');
  if (colon != std::string_view::npos) {
    const auto port = parse_port(rest.substr(colon + 1));
    if (!port) return std::nullopt;
    address.port = *port;
    rest = rest.substr(0, colon);
  }
  if (rest.empty() || rest.size() > kMaxHostLength) return std::nullopt;
  for (const char c : rest) {
    if (!is_host_char(c)) return std::nullopt;
  }
  address.host = rest;
  return address;
}

std::string to_base_url(const ServerAddress& address) { return std::string(kScheme) + to_shown_text(address); }

std::string to_shown_text(const ServerAddress& address) { return address.host + ':' + std::to_string(address.port); }

}  // namespace server_sync
