#pragma once
// The ESP-IDF log tags whose debug and verbose lines print request headers or passwords, the bearer token with them
// (ESP-IDF 5.5.1: esp_http_client's "Write header" line, http_auth, the websocket transport and client). Secrets never
// reach a log, whatever the build's log level: the HTTP clients hold these tags at INFO and the log ring keeps nothing
// of theirs above it. transport_ws also prints the whole upgrade request at ERROR when its write fails: EspWsClient
// turns that tag off before it sends a bearer token. Pure.
#include <array>

namespace shared {

inline constexpr std::array<const char*, 4> kSecretLogTags = {"HTTP_CLIENT", "HTTP_AUTH", "transport_ws",
                                                      "websocket_client"};

}  // namespace shared
