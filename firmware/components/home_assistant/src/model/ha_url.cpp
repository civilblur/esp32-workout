// Copied from esp32-music-display components/home_assistant/src/model/ha_url.cpp at a4cb6b61; changed: check_discovered_url added
#include "home_assistant/model/ha_url.h"

#include <algorithm>

#include "shared/model/outgoing_allowlist.h"

namespace home_assistant {

namespace {

constexpr std::string_view kSpaceChars = " \t\r\n";

std::string_view to_trimmed(std::string_view text) {
  const size_t first = text.find_first_not_of(kSpaceChars);
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = text.find_last_not_of(kSpaceChars);
  return text.substr(first, last - first + 1);
}

bool has_prefix(std::string_view text, std::string_view prefix) { return text.substr(0, prefix.size()) == prefix; }

// What a host name or an IP address is made of (make_outgoing_destination gives it in lower case).
bool is_host_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == ':';
}

}  // namespace

shared::Result<std::string> make_ha_url(std::string_view input) {
  std::string_view text = to_trimmed(input);
  const size_t scheme_end = text.find("://");
  while (text.size() > (scheme_end == std::string_view::npos ? 0 : scheme_end + 3) && text.back() == '/') {
    text.remove_suffix(1);
  }
  if (text.empty()) {
    return std::unexpected(shared::Error::input_invalid);
  }
  std::string url;
  if (scheme_end == std::string_view::npos) {
    const std::string_view host = text.substr(0, text.find('/'));
    url = "http://" + std::string{text};
    if (host.find(':') == std::string_view::npos) {
      url.insert(std::string_view{"http://"}.size() + host.size(), ":" + std::string{kDefaultPort});
    }
  } else {
    const std::string_view scheme = text.substr(0, scheme_end);
    if ((scheme != "http" && scheme != "https") || scheme_end + 3 == text.size()) {
      return std::unexpected(shared::Error::input_invalid);
    }
    url = std::string{text};
  }
  return url;
}

std::string make_ws_url(std::string_view ha_url) {
  std::string url;
  if (has_prefix(ha_url, "https://")) {
    url = "wss://" + std::string{ha_url.substr(8)};
  } else if (has_prefix(ha_url, "http://")) {
    url = "ws://" + std::string{ha_url.substr(7)};
  } else {
    url = std::string{ha_url};
  }
  return url + "/api/websocket";
}

std::string to_ha_host(std::string_view ha_url) {
  const size_t scheme_end = ha_url.find("://");
  std::string_view host = scheme_end == std::string_view::npos ? ha_url : ha_url.substr(scheme_end + 3);
  host = host.substr(0, host.find_first_of("/?#"));
  if (const size_t user_end = host.rfind('@'); user_end != std::string_view::npos) host.remove_prefix(user_end + 1);
  if (host.starts_with('[')) return std::string{host.substr(0, host.find(']') + 1)};  // IPv6, in brackets
  return std::string{host.substr(0, host.find(':'))};
}

std::string make_resource_url(std::string_view ha_url, std::string_view path) {
  if (has_prefix(path, "http://") || has_prefix(path, "https://")) {
    return std::string{path};
  }
  std::string url{ha_url};
  if (!has_prefix(path, "/")) {
    url += '/';
  }
  return url + std::string{path};
}

std::optional<std::string> make_discovered_url(const std::map<std::string, std::string>& txt_records) {
  for (const char* key : {"internal_url", "base_url"}) {
    const auto found = txt_records.find(key);
    if (found != txt_records.end() && !found->second.empty()) {
      return found->second;
    }
  }
  return std::nullopt;
}

std::optional<std::string> check_discovered_url(std::string_view value) {
  const bool is_https = has_prefix(value, "https://");
  if (!is_https && !has_prefix(value, "http://")) return std::nullopt;
  if (std::ranges::any_of(value, [](char c) { return c <= 0x20 || c >= 0x7F; })) return std::nullopt;
  const std::string_view scheme = is_https ? "https://" : "http://";
  std::string_view authority = value.substr(scheme.size());
  if (authority.ends_with('/')) authority.remove_suffix(1);
  if (authority.find_first_of("/?#@\\") != std::string_view::npos) return std::nullopt;
  const auto destination = shared::make_outgoing_destination(value);
  if (!destination || !std::ranges::all_of(destination->host, is_host_char)) return std::nullopt;
  return std::string{scheme} + shared::to_destination_text(*destination);
}

}  // namespace home_assistant
