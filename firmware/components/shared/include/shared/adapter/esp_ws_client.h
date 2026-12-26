// Copied from esp32-music-display components/home_assistant/include/home_assistant/adapter/esp_ws_client.h at a4cb6b61; changed: moved to shared; bearer token, close code, refused upgrade; core, stack and Scheduler given
#pragma once

// shared::WsClient over esp_websocket_client (device only). Call it on the main loop; its callbacks run there too.
// One esp_websocket_client per start_socket, with auto-reconnect off (the owner reconnects with backoff). It pings
// every 30 s and closes when no pong comes within 10 s; connect, read and write wait at most 10 s. Message chunks are
// joined with FrameAssembler; a message over kWsMessageMaxBytes, or with no memory for it, is dropped and logged.
// Whatever ends a socket (connect failure, pong timeout, server close, transport error) ends in one callback:
// on_upgrade_refused when the upgrade answered without 101 (a redirect too: never followed), else on_socket_closed
// with the server's close code (0: none). stop_socket gives none, and an older socket's events are dropped. Messages
// and the bearer token are never logged.

#include <cstdint>
#include <string>
#include <string_view>

#include "shared/port/scheduler.h"
#include "shared/port/ws_client.h"

namespace shared {

class EspWsClient final : public WsClient {
 public:
  // `loop` runs the callbacks. The client's task: pinned to `core`, its stack of `stack_bytes` in PSRAM.
  // Core 1 by default: on core 0 each received message (TLS decrypt) held off the panel's bounce-buffer refill there
  // now and then, and a late refill shifts the rest of that frame by 15 lines, a glitch row at Home Assistant's
  // message rate.
  explicit EspWsClient(Scheduler& loop, int core = 1, uint32_t stack_bytes = 8192)
      : loop_(loop), core_(core), stack_bytes_(stack_bytes) {}
  EspWsClient(const EspWsClient&) = delete;
  EspWsClient& operator=(const EspWsClient&) = delete;

  void start_socket(std::string url, std::string bearer_token = {}) override;
  void stop_socket() override;
  void send_text(std::string text) override;

 private:
  struct Socket;  // one esp_websocket_client and what its event handler needs; defined in the .cpp

  // esp_websocket_client's event handler (its task): forwards to the main loop. `event_base` is an esp_event_base_t.
  static void on_ws_event(void* arg, const char* event_base, int32_t event_id, void* event);
  static void on_closer_started(void* arg);  // a short task that stops and frees one Socket off the main loop
  static void start_socket_close(Socket* socket);
  void apply_socket_opened(uint32_t socket_count);
  void apply_text_received(uint32_t socket_count, std::string_view text);
  void apply_socket_finished(uint32_t socket_count, int32_t http_status, int32_t close_code);

  Scheduler& loop_;
  const int core_;
  const uint32_t stack_bytes_;
  Socket* socket_ = nullptr;   // the current socket, or nullptr
  uint32_t socket_count_ = 0;  // bumped per start and stop; events from an older socket are dropped
  bool is_open_ = false;
};

}  // namespace shared
