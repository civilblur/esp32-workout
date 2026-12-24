#pragma once
// The ESP-IDF log tags whose debug and verbose lines print request headers or passwords, the bearer token with them
// (ESP-IDF 5.5.1: esp_http_client's "Write header" line, http_auth, the websocket transport). Secrets never reach a log,
// whatever the build's log level: EspHttpClient holds these tags at INFO and the log ring keeps nothing of theirs above
// it. Pure.
#include <array>

namespace shared {

inline constexpr std::array<const char*, 3> kSecretLogTags = {"HTTP_CLIENT", "HTTP_AUTH", "transport_ws"};

}  // namespace shared
