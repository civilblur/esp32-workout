// Copied from esp32-music-display components/home_assistant/include/home_assistant/port/ws_client.h at a4cb6b61; changed: moved to shared; bearer token, close code, refused upgrade
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace shared {

// One WebSocket. The callbacks run on the main loop; `on_text_received` gets whole messages (valid during the call).
// A refused upgrade fires only on_upgrade_refused, never followed by on_socket_closed: exactly one of the two ends a
// failed start.
class WsClient {
 public:
  virtual ~WsClient() = default;
  // A non-empty `bearer_token` is sent as Authorization: Bearer <token> on the upgrade; a secret, never logged.
  virtual void start_socket(std::string url, std::string bearer_token = {}) = 0;
  virtual void stop_socket() = 0;
  virtual void send_text(std::string text) = 0;
  std::function<void()> on_socket_opened;
  std::function<void(int32_t close_code)> on_socket_closed;  // 0: no close frame (dropped, TCP refused, timed out)
  std::function<void(int32_t http_status)> on_upgrade_refused;  // the upgrade answered without 101 (401 …)
  std::function<void(std::string_view)> on_text_received;
};

}  // namespace shared
