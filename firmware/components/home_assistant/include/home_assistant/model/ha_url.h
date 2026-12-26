// Copied from esp32-music-display components/home_assistant/include/home_assistant/model/ha_url.h at a4cb6b61; changed: check_discovered_url added
#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace home_assistant {

inline constexpr std::string_view kDefaultPort = "8123";

// What the user typed → Home Assistant URL. Trims spaces; a bare host gets `http://` and, without a port, `:8123`;
// the scheme must be http or https; a trailing `/` is dropped. input_invalid when empty or another scheme.
shared::Result<std::string> make_ha_url(std::string_view input);

// http → ws, https → wss, plus `/api/websocket`.
std::string make_ws_url(std::string_view ha_url);

// The host of a Home Assistant URL, shown on the TIME SERVER list: the IP address or host name, without the scheme,
// any user name or password, the port and the path (`http://192.168.1.20:8123` → `192.168.1.20`).
std::string to_ha_host(std::string_view ha_url);

// A path from Home Assistant (e.g. `entity_picture`) → URL. An absolute http(s) URL is returned as it is.
std::string make_resource_url(std::string_view ha_url, std::string_view path);

// The URL from an mDNS `_home-assistant._tcp` TXT record: `internal_url`, else `base_url`, else nullopt.
std::optional<std::string> make_discovered_url(const std::map<std::string, std::string>& txt_records);

// A discovered value (anyone on the LAN can send it) → `scheme://host:port`, rebuilt from those three only (the
// scheme's own port when it has none; a lone trailing `/` is dropped). nullopt unless it is an http or https URL with
// a host: a user name, a path, a query, a fragment, a space or control character, and anything but a host name or an
// address are refused.
std::optional<std::string> check_discovered_url(std::string_view value);

}  // namespace home_assistant
