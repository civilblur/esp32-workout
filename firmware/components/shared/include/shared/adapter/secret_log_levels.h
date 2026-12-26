#pragma once

// The log levels of shared::kSecretLogTags on the board (device only).

namespace shared {

// Holds each tag at INFO or below. A tag already quieter stays so (transport_ws, which EspWsClient turns off).
void hold_secret_log_tags();

}  // namespace shared
