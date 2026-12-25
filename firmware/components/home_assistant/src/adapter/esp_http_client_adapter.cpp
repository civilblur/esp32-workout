// Copied from esp32-music-display components/home_assistant/src/adapter/esp_http_client_adapter.cpp at a4cb6b61; changed: Scheduler given; secret log tags; no outgoing gate (HaService applies it) or activity tracking; ESP_LOG
// HttpClient over esp_http_client: one worker task, requests in order, results posted to the main loop.
// Memory: the worker's stack (TLS handshakes and streamed bodies run on it) is in PSRAM; nothing on this task touches
// flash. esp_http_client's small header buffers are internal RAM; the response body is a std::vector sized from
// Content-Length, so a large body (/api/states) is one malloc that CONFIG_SPIRAM_USE_MALLOC places in PSRAM (anything
// over CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL). Each growth is checked against a trial allocation first: a body memory
// cannot hold fails with too_large. A streamed body (send_streamed_request) is never held: the callback pulls it
// through EspBodyStream, on the worker task, within kStreamedBodyTimeoutMs.
#include "home_assistant/adapter/esp_http_client_adapter.h"

#include <strings.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/idf_additions.h"
#include "mbedtls/x509.h"
#include "shared/adapter/heap_room.h"
#include "shared/model/secret_log_tags.h"

namespace home_assistant {
namespace {

constexpr const char* kLogTag = "ha_http";
// TLS handshakes and a streamed body's callback.
constexpr uint32_t kWorkerStackBytes = 12 * 1024;
constexpr UBaseType_t kWorkerPriority = 3;  // below the main loop (4): it blocks on the network
constexpr int kNetworkTimeoutMs = 10'000;   // per connect, write and read
constexpr int kRxBufferBytes = 2048;        // esp_http_client's receive buffer (headers and body pass through it)
constexpr int kTxBufferBytes = 1024;        // request line and headers (a bearer token is about 200 bytes)
constexpr size_t kReadChunkBytes = 4096;
constexpr size_t kBodySpareBytes = 256 * 1024;  // left free after a body: room for its parse
constexpr int64_t kStreamedBodyTimeoutMs = 60'000;  // a whole streamed body, however it trickles in

// Closes and frees the esp_http_client when a request ends, on every path.
struct ClientCleanup {
  esp_http_client_handle_t client;
  ~ClientCleanup() { esp_http_client_cleanup(client); }
};

// A failed connect: tls_rejected when the server's certificate did not verify (the login's "certificate isn't
// trusted"), else network_unreachable (DNS, refused, timeout, any other TLS failure).
shared::Error to_connect_error(esp_http_client_handle_t client) {
  int tls_code = 0;
  int tls_flags = 0;
  esp_http_client_get_and_clear_last_tls_error(client, &tls_code, &tls_flags);
  if (tls_flags != 0 || tls_code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
    return shared::Error::tls_rejected;
  }
  return shared::Error::network_unreachable;
}

// Grows `body` to `capacity_bytes`, only when one free block holds it with kBodySpareBytes left over (no exceptions:
// a failed allocation aborts). False, logged, when memory is too low.
bool reserve_body(std::vector<uint8_t>& body, size_t capacity_bytes) {
  if (!shared::has_free_block(capacity_bytes + kBodySpareBytes)) {  // no heap walk (heap_room.h)
    ESP_LOGW(kLogTag, "reply of %u bytes dropped: low memory", static_cast<unsigned>(capacity_bytes));
    return false;
  }
  body.reserve(capacity_bytes);
  return true;
}

// Reads the whole body. too_large as soon as it passes max_bytes or memory has no room for it; network_unreachable
// when the read fails. Without a Content-Length the body grows by doubling, each step checked first.
shared::Result<std::vector<uint8_t>> read_body(esp_http_client_handle_t client, int64_t content_length,
                                               size_t max_bytes) {
  const auto too_large = std::unexpected(shared::Error::too_large);
  std::vector<uint8_t> body;
  if (content_length > 0) {
    if (static_cast<uint64_t>(content_length) > max_bytes) {
      ESP_LOGW(kLogTag, "reply of %lld bytes is over the %u byte limit", static_cast<long long>(content_length),
               static_cast<unsigned>(max_bytes));
      return too_large;
    }
    // +1: the final read that returns 0 needs no growth
    if (!reserve_body(body, static_cast<size_t>(content_length) + 1)) return too_large;
  }
  for (;;) {
    const size_t used_bytes = body.size();
    if (used_bytes == body.capacity()) {
      const size_t capacity_bytes = std::min(std::max(used_bytes * 2, kReadChunkBytes), max_bytes + 1);
      if (capacity_bytes <= used_bytes || !reserve_body(body, capacity_bytes)) return too_large;
    }
    const size_t chunk_bytes = std::min(body.capacity() - used_bytes, kReadChunkBytes);
    body.resize(used_bytes + chunk_bytes);
    const int read_bytes =
        esp_http_client_read(client, reinterpret_cast<char*>(body.data() + used_bytes), static_cast<int>(chunk_bytes));
    if (read_bytes < 0) return std::unexpected(shared::Error::network_unreachable);
    body.resize(used_bytes + static_cast<size_t>(read_bytes));
    if (body.size() > max_bytes) return std::unexpected(shared::Error::too_large);
    if (read_bytes == 0) break;
  }
  if (content_length > 0 && !esp_http_client_is_complete_data_received(client)) {
    return std::unexpected(shared::Error::network_unreachable);  // the connection ended early
  }
  return body;
}

// A 2xx body as the streamed request's callback reads it.
class EspBodyStream final : public HttpBodyStream {
 public:
  EspBodyStream(esp_http_client_handle_t client, int64_t content_length, size_t max_bytes)
      : client_(client),
        content_length_(content_length),
        max_bytes_(max_bytes),
        deadline_us_(esp_timer_get_time() + kStreamedBodyTimeoutMs * 1000) {}

  shared::Result<size_t> fetch_body_bytes(std::span<uint8_t> buffer) override {
    if (buffer.empty()) return size_t{0};
    if (esp_timer_get_time() > deadline_us_) {
      ESP_LOGW(kLogTag, "streamed reply too slow: %u bytes in %lld s", static_cast<unsigned>(read_bytes_),
               static_cast<long long>(kStreamedBodyTimeoutMs / 1000));
      return std::unexpected(shared::Error::network_unreachable);
    }
    const size_t chunk_bytes = std::min(buffer.size(), kReadChunkBytes);
    const int read_bytes = esp_http_client_read(client_, reinterpret_cast<char*>(buffer.data()),
                                                static_cast<int>(chunk_bytes));
    if (read_bytes < 0) return std::unexpected(shared::Error::network_unreachable);
    if (read_bytes == 0) {
      if (content_length_ > 0 && !esp_http_client_is_complete_data_received(client_)) {
        return std::unexpected(shared::Error::network_unreachable);  // the connection ended early
      }
      return size_t{0};
    }
    read_bytes_ += static_cast<size_t>(read_bytes);
    if (read_bytes_ > max_bytes_) {
      ESP_LOGW(kLogTag, "streamed reply passed the %u byte limit", static_cast<unsigned>(max_bytes_));
      return std::unexpected(shared::Error::too_large);
    }
    return static_cast<size_t>(read_bytes);
  }

  size_t get_read_bytes() const { return read_bytes_; }

 private:
  esp_http_client_handle_t client_;
  int64_t content_length_;
  size_t max_bytes_;
  int64_t deadline_us_;
  size_t read_bytes_ = 0;
};

// Keeps the reply's Date header (Home Assistant's clock, the board's first source of time) in the request's
// user data. Runs on the worker task, inside esp_http_client_fetch_headers.
esp_err_t on_http_event(esp_http_client_event_t* event) {
  if (event->event_id == HTTP_EVENT_ON_HEADER && event->header_key != nullptr && event->header_value != nullptr &&
      strcasecmp(event->header_key, "Date") == 0) {
    static_cast<std::string*>(event->user_data)->assign(event->header_value);
  }
  return ESP_OK;
}

// Sends one request and waits for the whole response; a 2xx body goes to on_body_streamed when it is set (the
// response's body then stays empty). Runs on the worker task.
shared::Result<HttpResponse> send_blocking_request(const HttpRequest& request,
                                                   const BodyStreamCallback& on_body_streamed) {
  esp_http_client_config_t config = {};
  config.url = request.url.c_str();
  config.method = request.method == HttpMethod::post ? HTTP_METHOD_POST : HTTP_METHOD_GET;
  config.timeout_ms = kNetworkTimeoutMs;
  config.disable_auto_redirect = true;
  config.buffer_size = kRxBufferBytes;
  config.buffer_size_tx = kTxBufferBytes;
  config.crt_bundle_attach = esp_crt_bundle_attach;  // used for https only
  std::string date_header;
  config.event_handler = on_http_event;
  config.user_data = &date_header;
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) return std::unexpected(shared::Error::network_unreachable);  // a URL it cannot parse
  const ClientCleanup cleanup{client};

  if (!request.content_type.empty()) esp_http_client_set_header(client, "Content-Type", request.content_type.c_str());
  if (!request.bearer_token.empty()) {
    const std::string authorization = "Bearer " + request.bearer_token;
    esp_http_client_set_header(client, "Authorization", authorization.c_str());
  }

  const int64_t sent_us = esp_timer_get_time();
  if (esp_http_client_open(client, static_cast<int>(request.body.size())) != ESP_OK) {
    return std::unexpected(to_connect_error(client));
  }
  if (!request.body.empty() &&
      esp_http_client_write(client, request.body.data(), static_cast<int>(request.body.size())) !=
          static_cast<int>(request.body.size())) {
    return std::unexpected(shared::Error::network_unreachable);
  }
  const int64_t content_length = esp_http_client_fetch_headers(client);
  if (content_length < 0) return std::unexpected(shared::Error::network_unreachable);

  HttpResponse response;
  response.status_code = esp_http_client_get_status_code(client);
  const int64_t headers_us = esp_timer_get_time();
  response.date_header = std::move(date_header);
  response.headers_round_trip_ms = (headers_us - sent_us) / 1000;
  response.headers_uptime_ms = headers_us / 1000;
  if (on_body_streamed) {
    if (response.status_code < 200 || response.status_code >= 300) return response;  // body unread: not wanted
    if (content_length > 0 && static_cast<uint64_t>(content_length) > request.max_bytes) {
      ESP_LOGW(kLogTag, "reply of %lld bytes is over the %u byte limit", static_cast<long long>(content_length),
               static_cast<unsigned>(request.max_bytes));
      return std::unexpected(shared::Error::too_large);
    }
    EspBodyStream stream(client, content_length, request.max_bytes);
    on_body_streamed(stream);
    ESP_LOGI(kLogTag, "streamed reply: %u bytes read", static_cast<unsigned>(stream.get_read_bytes()));
    return response;
  }
  auto body = read_body(client, content_length, request.max_bytes);
  if (!body) return std::unexpected(body.error());
  response.body = std::move(*body);
  return response;
}

}  // namespace

EspHttpClient::EspHttpClient(shared::Scheduler& loop) : loop_(loop) {
  // At debug level ESP-IDF prints every request header, the Authorization header with the bearer token among them.
  for (const char* tag : shared::kSecretLogTags) esp_log_level_set(tag, ESP_LOG_INFO);
  if (xTaskCreatePinnedToCoreWithCaps(on_worker_started, "ha_http", kWorkerStackBytes, this, kWorkerPriority,
                                      &worker_task_, tskNO_AFFINITY, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    worker_task_ = nullptr;
    ESP_LOGE(kLogTag, "worker task not created; every request will fail");
  }
}

void EspHttpClient::send_request(HttpRequest request, std::function<void(shared::Result<HttpResponse>)> on_done) {
  send_streamed_request(std::move(request), {}, std::move(on_done));
}

void EspHttpClient::send_streamed_request(HttpRequest request, BodyStreamCallback on_body_streamed,
                                          std::function<void(shared::Result<HttpResponse>)> on_done) {
  if (worker_task_ == nullptr) {
    loop_.post_job([on_done = std::move(on_done)] { on_done(std::unexpected(shared::Error::network_unreachable)); });
    return;
  }
  {
    const std::lock_guard lock(queue_mutex_);
    pending_requests_.push_back({std::move(request), std::move(on_body_streamed), std::move(on_done)});
  }
  xTaskNotifyGive(worker_task_);
}

bool EspHttpClient::get_next_request(PendingRequest& next) {
  const std::lock_guard lock(queue_mutex_);
  if (pending_requests_.empty()) return false;
  next = std::move(pending_requests_.front());
  pending_requests_.pop_front();
  return true;
}

void EspHttpClient::on_worker_started(void* arg) {
  auto* self = static_cast<EspHttpClient*>(arg);
  for (;;) {
    PendingRequest next;
    while (self->get_next_request(next)) {
      shared::Result<HttpResponse> result = send_blocking_request(next.request, next.on_body_streamed);
      // The path only: no host, no query.
      const std::string_view url = next.request.url;
      const size_t path_start = url.find('/', url.find("//") == std::string_view::npos ? 0 : url.find("//") + 2);
      std::string path{path_start == std::string_view::npos ? std::string_view{} : url.substr(path_start)};
      path = path.substr(0, path.find('?'));
      if (result) {
        ESP_LOGI(kLogTag, "http %s -> %d, %u bytes", path.c_str(), result->status_code,
                 static_cast<unsigned>(result->body.size()));
      } else {
        const std::string_view error_name = shared::to_error_name(result.error());
        ESP_LOGI(kLogTag, "http %s failed: %.*s", path.c_str(), static_cast<int>(error_name.size()), error_name.data());
      }
      self->loop_.post_job([on_done = std::move(next.on_done), result = std::move(result)]() mutable {
        on_done(std::move(result));
      });
      next = {};  // drop the request (password, token) now, not at the next one
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // until send_request queues one
  }
}

}  // namespace home_assistant
