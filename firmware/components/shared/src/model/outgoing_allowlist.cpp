// Copied from esp32-music-display components/shared/src/model/outgoing_allowlist.cpp at a4cb6b61; changed: no time servers or is_ipv4_address
#include "shared/model/outgoing_allowlist.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace shared {
namespace {

char to_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string_view trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  return text;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// 1–65535, digits only.
Result<uint16_t> make_port(std::string_view text) {
  if (text.empty() || text.size() > 5 || !std::ranges::all_of(text, is_digit)) {
    return std::unexpected(Error::input_invalid);
  }
  uint32_t value = 0;
  for (const char c : text) value = value * 10 + static_cast<uint32_t>(c - '0');
  if (value == 0 || value > 65535) return std::unexpected(Error::input_invalid);
  return static_cast<uint16_t>(value);
}

uint16_t get_scheme_port(std::string_view scheme) {
  if (scheme == "http" || scheme == "ws") return 80;
  if (scheme == "https" || scheme == "wss") return 443;
  return 0;
}

}  // namespace

Result<OutgoingDestination> make_outgoing_destination(std::string_view address, uint16_t default_port) {
  std::string_view text = trim(address);
  uint16_t port = default_port;
  if (const size_t scheme_end = text.find("://"); scheme_end != std::string_view::npos) {
    std::string scheme(text.substr(0, scheme_end));
    std::ranges::transform(scheme, scheme.begin(), to_lower);
    port = get_scheme_port(scheme);
    if (port == 0) return std::unexpected(Error::input_invalid);
    text.remove_prefix(scheme_end + 3);
  }
  text = text.substr(0, text.find_first_of("/?#"));
  if (const size_t user_end = text.rfind('@'); user_end != std::string_view::npos) text.remove_prefix(user_end + 1);
  std::string_view host = text;
  std::string_view port_text;
  if (text.starts_with('[')) {  // IPv6, in brackets
    const size_t close = text.find(']');
    if (close == std::string_view::npos) return std::unexpected(Error::input_invalid);
    host = text.substr(1, close - 1);
    const std::string_view rest = text.substr(close + 1);
    if (!rest.empty()) {
      if (!rest.starts_with(':')) return std::unexpected(Error::input_invalid);
      port_text = rest.substr(1);
      if (port_text.empty()) return std::unexpected(Error::input_invalid);
    }
  } else if (const size_t colon = text.find(':'); colon != std::string_view::npos) {
    host = text.substr(0, colon);
    port_text = text.substr(colon + 1);
    if (port_text.empty()) return std::unexpected(Error::input_invalid);
  }
  if (!port_text.empty()) {
    const Result<uint16_t> typed_port = make_port(port_text);
    if (!typed_port) return std::unexpected(typed_port.error());
    port = *typed_port;
  }
  if (host.ends_with('.')) host.remove_suffix(1);
  const bool has_bad_char = std::ranges::any_of(host, [](char c) {
    return static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F;
  });
  if (host.empty() || has_bad_char || port == 0) return std::unexpected(Error::input_invalid);
  OutgoingDestination destination{.host = std::string(host), .port = port};
  std::ranges::transform(destination.host, destination.host.begin(), to_lower);
  return destination;
}

std::string to_destination_text(const OutgoingDestination& destination) {
  const bool is_ipv6 = destination.host.find(':') != std::string::npos;
  return (is_ipv6 ? "[" + destination.host + "]" : destination.host) + ":" + std::to_string(destination.port);
}

std::string to_outgoing_refused_text(const OutgoingDestination& destination) {
  return "outgoing refused: " + to_destination_text(destination) + " (not set by the owner)";
}

OutgoingAllowlist make_outgoing_allowlist(std::span<const std::string> addresses) {
  OutgoingAllowlist allowlist;
  for (const std::string& address : addresses) {
    if (trim(address).empty()) continue;
    Result<OutgoingDestination> destination = make_outgoing_destination(address);
    if (destination && !is_destination_allowed(allowlist, *destination)) {
      allowlist.destinations.push_back(std::move(*destination));
    }
  }
  return allowlist;
}

bool is_destination_allowed(const OutgoingAllowlist& allowlist, const OutgoingDestination& destination) {
  return std::ranges::find(allowlist.destinations, destination) != allowlist.destinations.end();
}

}  // namespace shared
