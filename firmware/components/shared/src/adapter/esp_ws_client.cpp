// Copied from esp32-music-display components/home_assistant/src/adapter/esp_ws_client.cpp at a4cb6b61; changed: moved to shared; bearer header, close code and refused upgrade; secret log tags; no outgoing gate (HaService applies it) or activity tracking; Scheduler, core and stack given; tags ha_ws and ha_ws_close now ws and ws_close; ESP_LOGI for shared::log_info
// shared::WsClient over esp_websocket_client. The client's own task runs the connection and calls on_ws_event; every
// event becomes a job on the main loop tagged with its socket's count, and the main loop drops events of a socket it
// has moved past. Stopping a client blocks until its task ends (up to the 10 s connect timeout), so a short closer task
// does that and frees the Socket, never the main loop.
// Memory: the client's task stack (TLS handshakes run on it; websocket_task_memory.h) and its two 4 KB frame buffers
// are in PSRAM; a message (joined from chunks or not) is kept in PSRAM (get_psram_memory) until the main loop has
// parsed it: as std::string, one under 16 KB would sit in the chip's RAM.
#include "shared/adapter/esp_ws_client.h"

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "shared/adapter/heap_room.h"
#include "shared/adapter/psram_memory.h"
#include "shared/adapter/secret_log_levels.h"
#include "shared/model/frame_assembler.h"

namespace shared {
namespace {

constexpr const char* kLogTag = "ws";
// One frame chunk; longer messages arrive in several DATA events. Over 4096 so its two buffers go to PSRAM
// (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL keeps blocks up to 4096 internal).
constexpr int kBufferBytes = 4100;
constexpr int kTaskPriority = 5;            // esp_websocket_client's default
constexpr int kNetworkTimeoutMs = 10'000;   // connect, handshake, read and write
constexpr int kPingIntervalS = 30;
constexpr int kPongTimeoutS = 10;
constexpr uint32_t kSendTimeoutMs = 1000;    // waits for the client's lock while it reads a message
constexpr uint32_t kCloserStackBytes = 3 * 1024;
constexpr UBaseType_t kCloserPriority = 3;
constexpr uint8_t kTextOpcode = 0x1;
constexpr int32_t kSwitchingProtocols = 101;
constexpr size_t kJoinSpareBytes = 64 * 1024;  // left free after a joined message

// A message's first chunk: false (and logged) when the message is too long to keep or memory has no block for it.
bool can_keep_message(size_t message_bytes) {
  if (message_bytes > kWsMessageMaxBytes) {
    ESP_LOGW(kLogTag, "message of %u bytes over the %u byte limit; dropped", static_cast<unsigned>(message_bytes),
             static_cast<unsigned>(kWsMessageMaxBytes));
    return false;
  }
  if (!has_free_block(message_bytes + kJoinSpareBytes)) {  // no heap walk (heap_room.h)
    ESP_LOGW(kLogTag, "message of %u bytes dropped: low memory", static_cast<unsigned>(message_bytes));
    return false;
  }
  return true;
}

}  // namespace

struct EspWsClient::Socket {
  EspWsClient* owner = nullptr;
  uint32_t socket_count = 0;
  Scheduler* loop = nullptr;
  esp_websocket_client_handle_t client = nullptr;
  FrameAssembler frame_assembler{shared::get_psram_memory()};  // used on the client's task only
};

void EspWsClient::start_socket(std::string url, std::string bearer_token) {
  stop_socket();
  // Debug lines of these tags print the upgrade's headers. transport_ws prints them at ERROR too (a failed write of the
  // upgrade): off for good once a token goes out.
  hold_secret_log_tags();
  if (!bearer_token.empty()) esp_log_level_set("transport_ws", ESP_LOG_NONE);
  auto* socket = new Socket{this, ++socket_count_, &loop_, nullptr, FrameAssembler{get_psram_memory()}};

  esp_websocket_client_config_t config = {};
  config.uri = url.c_str();  // copied by esp_websocket_client_init
  config.disable_auto_reconnect = true;
  config.buffer_size = kBufferBytes;
  config.task_stack = static_cast<int>(stack_bytes_);
  config.task_prio = kTaskPriority;
  config.task_core_id_set = true;
  config.task_core_id = core_;
  config.network_timeout_ms = kNetworkTimeoutMs;
  config.ping_interval_sec = kPingIntervalS;
  config.pingpong_timeout_sec = kPongTimeoutS;
  config.crt_bundle_attach = esp_crt_bundle_attach;  // used for wss only
  socket->client = esp_websocket_client_init(&config);
  const std::string authorization = bearer_token.empty() ? std::string{} : "Bearer " + bearer_token;
  if (socket->client == nullptr ||
      (!authorization.empty() &&
       esp_websocket_client_append_header(socket->client, "Authorization", authorization.c_str()) != ESP_OK) ||
      esp_websocket_register_events(socket->client, WEBSOCKET_EVENT_ANY, on_ws_event, socket) != ESP_OK ||
      esp_websocket_client_start(socket->client) != ESP_OK) {
    ESP_LOGW(kLogTag, "socket not started");
    if (socket->client != nullptr) esp_websocket_client_destroy(socket->client);  // not running: returns at once
    delete socket;
    loop_.post_job([this, socket_count = socket_count_] { apply_socket_finished(socket_count, 0, 0); });
    return;
  }
  socket_ = socket;
}

void EspWsClient::stop_socket() {
  ++socket_count_;
  is_open_ = false;
  if (socket_ == nullptr) return;
  start_socket_close(socket_);
  socket_ = nullptr;
}

void EspWsClient::send_text(std::string text) {
  if (socket_ == nullptr || !is_open_) {
    ESP_LOGW(kLogTag, "message not sent: socket not open");
    return;
  }
  const int sent_bytes = esp_websocket_client_send_text(socket_->client, text.data(), static_cast<int>(text.size()),
                                                        pdMS_TO_TICKS(kSendTimeoutMs));
  if (sent_bytes != static_cast<int>(text.size())) {
    // A failed write aborts the connection inside esp_websocket_client, which then ends with on_socket_closed.
    ESP_LOGW(kLogTag, "message not sent (%u bytes)", static_cast<unsigned>(text.size()));
  } else {
    ESP_LOGD(kLogTag, "message sent (%u bytes)", static_cast<unsigned>(text.size()));
  }
}

void EspWsClient::apply_socket_opened(uint32_t socket_count) {
  if (socket_count != socket_count_ || socket_ == nullptr) return;
  is_open_ = true;
  ESP_LOGI(kLogTag, "socket open");
  if (on_socket_opened) on_socket_opened();
  // ESP-IDF 5.5.1's transport_ws keeps bytes that arrive with the upgrade reply (Home Assistant's auth_required) in
  // its own buffer, but its poll only checks the socket, so the client doesn't read them until the socket next has
  // data: Home Assistant closing it 10 s later for a missing auth. A ping makes Home Assistant answer at once; the
  // client then reads the buffered message first.
  esp_websocket_client_send_with_opcode(socket_->client, WS_TRANSPORT_OPCODES_PING, nullptr, 0,
                                        pdMS_TO_TICKS(kSendTimeoutMs));
}

void EspWsClient::apply_text_received(uint32_t socket_count, std::string_view text) {
  if (socket_count != socket_count_ || !is_open_) return;
  if (on_text_received) on_text_received(text);
}

void EspWsClient::apply_socket_finished(uint32_t socket_count, int32_t http_status, int32_t close_code) {
  if (socket_count != socket_count_) return;
  ++socket_count_;
  is_open_ = false;
  if (socket_ != nullptr) {
    start_socket_close(socket_);  // its task has ended: frees it at once
    socket_ = nullptr;
  }
  if (http_status > 0 && http_status != kSwitchingProtocols) {  // -1: a reply that is not HTTP
    ESP_LOGI(kLogTag, "upgrade refused: HTTP %d", static_cast<int>(http_status));
    if (on_upgrade_refused) on_upgrade_refused(http_status);
    return;
  }
  ESP_LOGI(kLogTag, "socket closed (code %d)", static_cast<int>(close_code));
  if (on_socket_closed) on_socket_closed(close_code);
}

void EspWsClient::on_ws_event(void* arg, const char*, int32_t event_id, void* event) {
  auto* socket = static_cast<Socket*>(arg);
  auto* owner = socket->owner;
  const uint32_t socket_count = socket->socket_count;
  Scheduler& loop = *socket->loop;
  switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED:
      loop.post_job([owner, socket_count] { owner->apply_socket_opened(socket_count); });
      break;
    case WEBSOCKET_EVENT_DATA: {
      const auto* frame = static_cast<const esp_websocket_event_data_t*>(event);
      if (frame->op_code != kTextOpcode || frame->data_len < 0 || frame->payload_offset < 0 ||
          frame->payload_len < 0) {
        break;  // ping, pong, close and binary frames
      }
      if (frame->payload_offset == 0 && !can_keep_message(static_cast<size_t>(frame->payload_len))) {
        socket->frame_assembler = FrameAssembler{get_psram_memory()};  // its later chunks: dropped too
        break;
      }
      std::optional<std::pmr::string> text = socket->frame_assembler.apply_chunk(
          std::string_view(frame->data_ptr, static_cast<size_t>(frame->data_len)),
          static_cast<size_t>(frame->payload_offset), static_cast<size_t>(frame->payload_len));
      if (text) {
        loop.post_job(
            [owner, socket_count, text = std::move(*text)] { owner->apply_text_received(socket_count, text); });
      }
      break;
    }
    case WEBSOCKET_EVENT_FINISH: {  // the client's task is ending, whatever the cause
      // The client fills both into every event: the upgrade's status when it failed, the server's close frame's code.
      const auto* finished = static_cast<const esp_websocket_event_data_t*>(event);
      const int32_t http_status = finished->error_handle.esp_ws_handshake_status_code;
      const int32_t close_code = finished->close_status_code;
      loop.post_job([owner, socket_count, http_status, close_code] {
        owner->apply_socket_finished(socket_count, http_status, close_code);
      });
      break;
    }
    default:
      break;
  }
}

void EspWsClient::start_socket_close(Socket* socket) {
  if (xTaskCreate(on_closer_started, "ws_close", kCloserStackBytes, socket, kCloserPriority, nullptr) == pdPASS) {
    return;
  }
  ESP_LOGW(kLogTag, "closer task not created; closing on the main loop");
  esp_websocket_client_destroy(socket->client);
  delete socket;
}

void EspWsClient::on_closer_started(void* arg) {
  auto* socket = static_cast<Socket*>(arg);
  esp_websocket_client_destroy(socket->client);  // stops the client's task first; its last events are dropped
  delete socket;
  vTaskDelete(nullptr);
}

}  // namespace shared
