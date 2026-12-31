// shared::HttpClient over esp_http_client: one worker task, interactive requests first, a kept connection per host.
// From esp32-music-display's esp_http_client_adapter.cpp (its body reading, its TLS error mapping, its Date header
// handler); with SL's own needs on top: two priorities, the unwanted request
// dropped unsent, Retry-After, a whole-request deadline, the connection kept 75 s and a body streamed through the
// request's on_chunk (a trip reply's key filter: only the kept part is held).
// Memory: the worker's 12 KB stack is internal RAM (design "Tasks, cores and locking"; TLS handshakes and the SL
// parsers run on it). The TLS contexts are in PSRAM (CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC); a reply body is one std::string that
// CONFIG_SPIRAM_USE_MALLOC places in PSRAM (anything over CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL), each growth checked
// against a probe allocation first (no exceptions: a failed allocation in a container aborts). A streamed body reads
// through one kReadChunkBytes buffer in PSRAM, never on the worker's stack, and its kept body starts above the
// always-internal size, so a trip reply takes no internal RAM.
#include "shared/adapter/esp_http_client.h"

#include <strings.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "mbedtls/x509.h"
#include "shared/adapter/heap_room.h"
#include "shared/model/request_gap.h"
#include "shared/adapter/secret_log_levels.h"

namespace shared {
namespace {

constexpr const char* kLogTag = "http";
constexpr uint32_t kWorkerStackBytes = 12 * 1024;  // a TLS handshake or a trips parse (128 KB kept), with margin
constexpr UBaseType_t kWorkerPriority = 3;  // below the main loop and LVGL (4): it blocks on the network
constexpr BaseType_t kWorkerCore = 1;
constexpr int64_t kStepTimeoutMs = 10'000;     // per connect (with TLS), write and read
constexpr int64_t kRequestTimeoutMs = 20'000;  // a whole request, however it trickles in
constexpr int64_t kKeepOpenMs = 75'000;        // a connection's life after its last reply (spec "Request budget")
constexpr int kRxBufferBytes = 2048;           // esp_http_client's receive buffer (headers and body pass through it)
constexpr int kTxBufferBytes = 1024;           // the request line and headers: a URL and a bearer token
constexpr size_t kReadChunkBytes = 4096;
constexpr size_t kBodySpareBytes = 64 * 1024;  // left free after a body: room for its parse
// What on_chunk may keep beyond a chunk's own bytes: bytes it held back from earlier chunks (the key filter: a key of
// up to 32 bytes, its quote and a comma).
constexpr size_t kChunkSpareBytes = 64;
// A streamed body's first reserve: over CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (4096), so it lands in PSRAM too.
constexpr size_t kFirstStreamedBytes = kReadChunkBytes + kChunkSpareBytes;
constexpr uint32_t kStackLogStepBytes = 256;   // a new low of the worker's stack is logged in these steps

int64_t get_now_ms() { return esp_timer_get_time() / 1000; }

// "https://host:port/path?query" → "https://host:port", the key of a kept connection.
std::string_view get_origin(std::string_view url) {
  const size_t scheme_end = url.find("://");
  const size_t host_start = scheme_end == std::string_view::npos ? 0 : scheme_end + 3;
  const size_t host_end = url.find_first_of("/?#", host_start);
  return url.substr(0, host_end);
}

// The host alone, as the log names it: never a path or a query.
std::string_view get_host(std::string_view url) {
  const std::string_view origin = get_origin(url);
  const size_t scheme_end = origin.find("://");
  return scheme_end == std::string_view::npos ? origin : origin.substr(scheme_end + 3);
}

// Retry-After in seconds (RFC 9110 delay-seconds; the HTTP-date form is not read: SL sends seconds).
std::optional<int32_t> parse_retry_after_s(std::string_view text) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  if (text.empty() || text.size() > 9) return std::nullopt;
  int32_t seconds = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return std::nullopt;
    seconds = seconds * 10 + (c - '0');
  }
  return seconds;
}

// X-Server-Time-Ms: digits only; 15 of them are past any real time and fit int64.
std::optional<int64_t> parse_server_time_ms(std::string_view text) {
  if (text.empty() || text.size() > 15) return std::nullopt;
  int64_t unix_ms = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return std::nullopt;
    unix_ms = unix_ms * 10 + (c - '0');
  }
  return unix_ms;
}

// The reply headers this client reads, filled by on_http_event on the worker inside esp_http_client_fetch_headers.
struct ReplyHeaders {
  std::string date;
  std::optional<int32_t> retry_after_s;
  std::optional<int64_t> server_time_ms;
  bool has_content_length = false;
  bool is_connection_close = false;
};

esp_err_t on_http_event(esp_http_client_event_t* event) {
  if (event->event_id != HTTP_EVENT_ON_HEADER || event->header_key == nullptr || event->header_value == nullptr ||
      event->user_data == nullptr) {
    return ESP_OK;
  }
  auto& headers = *static_cast<ReplyHeaders*>(event->user_data);
  if (strcasecmp(event->header_key, "Date") == 0) {
    headers.date.assign(event->header_value);
  } else if (strcasecmp(event->header_key, "Retry-After") == 0) {
    headers.retry_after_s = parse_retry_after_s(event->header_value);
  } else if (strcasecmp(event->header_key, "X-Server-Time-Ms") == 0) {
    headers.server_time_ms = parse_server_time_ms(event->header_value);
  } else if (strcasecmp(event->header_key, "Content-Length") == 0) {
    headers.has_content_length = true;
  } else if (strcasecmp(event->header_key, "Connection") == 0 && strcasecmp(event->header_value, "close") == 0) {
    headers.is_connection_close = true;
  }
  return ESP_OK;
}

// A failed connect: tls_rejected when the server's certificate did not verify, else network_unreachable (DNS,
// refused, timeout, any other TLS failure). The reference's to_connect_error.
Error to_connect_error(esp_http_client_handle_t client) {
  int tls_code = 0;
  int tls_flags = 0;
  esp_http_client_get_and_clear_last_tls_error(client, &tls_code, &tls_flags);
  if (tls_flags != 0 || tls_code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return Error::tls_rejected;
  return Error::network_unreachable;
}

// One host's esp_http_client, kept between requests (worker only). esp_http_client holds &headers as its user data,
// so a Connection never moves (Connections keeps each behind a unique_ptr).
struct Connection {
  std::string origin;
  esp_http_client_handle_t client = nullptr;
  bool is_open = false;  // a TCP/TLS connection is up (esp_http_client reuses it on the next open)
  int64_t last_used_ms = 0;
  ReplyHeaders headers;
};

class Connections {
 public:
  Connections() = default;
  Connections(const Connections&) = delete;
  Connections& operator=(const Connections&) = delete;
  ~Connections() {
    for (const auto& connection : connections_) esp_http_client_cleanup(connection->client);
  }

  // The origin's connection, made when there is none; nullptr when esp_http_client cannot be made (a bad URL).
  Connection* get(const std::string& url) {
    const std::string_view origin = get_origin(url);
    for (const auto& connection : connections_) {
      if (connection->origin == origin) return connection.get();
    }
    auto added = std::make_unique<Connection>();
    added->origin = std::string(origin);
    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = static_cast<int>(kStepTimeoutMs);
    config.disable_auto_redirect = true;
    config.buffer_size = kRxBufferBytes;
    config.buffer_size_tx = kTxBufferBytes;
    config.crt_bundle_attach = esp_crt_bundle_attach;  // used for https only
    config.event_handler = on_http_event;
    config.user_data = &added->headers;
    added->client = esp_http_client_init(&config);
    if (added->client == nullptr) return nullptr;
    connections_.push_back(std::move(added));
    return connections_.back().get();
  }

  // Frees a connection whose link is closed (its handle and buffers with it); the next request makes a new one.
  void drop(const Connection& connection) {
    std::erase_if(connections_, [&](const std::unique_ptr<Connection>& kept) {
      if (kept.get() != &connection) return false;
      esp_http_client_cleanup(kept->client);
      return true;
    });
  }

  // Closes the connections idle for kKeepOpenMs; returns the wait until the next one is due, in ms (nullopt: none).
  std::optional<int64_t> close_idle(int64_t now_ms) {
    std::erase_if(connections_, [now_ms](const std::unique_ptr<Connection>& connection) {
      if (now_ms - connection->last_used_ms < kKeepOpenMs) return false;
      const std::string_view host = get_host(connection->origin);
      ESP_LOGI(kLogTag, "%.*s closed after %d s idle", static_cast<int>(host.size()), host.data(),
               static_cast<int>(kKeepOpenMs / 1000));
      esp_http_client_cleanup(connection->client);
      return true;
    });
    std::optional<int64_t> next_ms;
    for (const auto& connection : connections_) {
      const int64_t due_ms = connection->last_used_ms + kKeepOpenMs - now_ms;
      next_ms = next_ms ? std::min(*next_ms, due_ms) : due_ms;
    }
    return next_ms;
  }

 private:
  std::vector<std::unique_ptr<Connection>> connections_;
};

// The time left before the request's deadline, as the next step's timeout (at most kStepTimeoutMs); 0: none left.
int get_step_timeout_ms(int64_t deadline_ms) {
  const int64_t left_ms = deadline_ms - get_now_ms();
  return left_ms <= 0 ? 0 : static_cast<int>(std::min(left_ms, kStepTimeoutMs));
}

// Grows `body` to `capacity_bytes`, only when one free block holds it with kBodySpareBytes left over. False, logged,
// when memory is too low.
bool reserve_body(std::string& body, size_t capacity_bytes) {
  if (!has_free_block(capacity_bytes + kBodySpareBytes)) {
    ESP_LOGW(kLogTag, "reply of %u bytes dropped: low memory", static_cast<unsigned>(capacity_bytes));
    return false;
  }
  body.reserve(capacity_bytes);
  return true;
}

// Reads the whole body before the deadline. too_large as soon as it passes max_bytes or memory has no room for it;
// network_unreachable when a read fails or the deadline passes. Without a Content-Length the body grows by doubling.
Result<std::string> read_body(esp_http_client_handle_t client, int64_t content_length, size_t max_bytes,
                              int64_t deadline_ms) {
  const auto too_large = std::unexpected(Error::too_large);
  std::string body;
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
    const int timeout_ms = get_step_timeout_ms(deadline_ms);
    if (timeout_ms == 0) {
      ESP_LOGW(kLogTag, "reply too slow: %u bytes in %d s", static_cast<unsigned>(body.size()),
               static_cast<int>(kRequestTimeoutMs / 1000));
      return std::unexpected(Error::network_unreachable);
    }
    esp_http_client_set_timeout_ms(client, timeout_ms);
    const size_t used_bytes = body.size();
    if (used_bytes == body.capacity()) {
      const size_t capacity_bytes = std::min(std::max(used_bytes * 2, kReadChunkBytes), max_bytes + 1);
      if (capacity_bytes <= used_bytes || !reserve_body(body, capacity_bytes)) return too_large;
    }
    const size_t chunk_bytes = std::min(body.capacity() - used_bytes, kReadChunkBytes);
    body.resize(used_bytes + chunk_bytes);
    const int read_bytes = esp_http_client_read(client, body.data() + used_bytes, static_cast<int>(chunk_bytes));
    if (read_bytes < 0) return std::unexpected(Error::network_unreachable);
    body.resize(used_bytes + static_cast<size_t>(read_bytes));
    if (body.size() > max_bytes) return too_large;
    if (read_bytes == 0) break;
  }
  if (!esp_http_client_is_complete_data_received(client)) {
    return std::unexpected(Error::network_unreachable);  // the connection ended early
  }
  return body;
}

// Streams the body through request.on_chunk before the deadline: the raw bytes pass through one heap buffer of
// kReadChunkBytes and only what on_chunk keeps is held, grown with the same memory check as read_body's (before each
// on_chunk call, so its appends never grow the string themselves). is_first: the first chunk of this attempt.
// too_large as soon as the raw stream passes max_raw_bytes (0: no cap) or the kept body max_bytes.
Result<std::string> read_streamed_body(esp_http_client_handle_t client, int64_t content_length,
                                       const HttpRequest& request, int64_t deadline_ms) {
  const auto too_large = std::unexpected(Error::too_large);
  const size_t max_raw_bytes = request.max_raw_bytes == 0 ? SIZE_MAX : request.max_raw_bytes;
  if (content_length > 0 && static_cast<uint64_t>(content_length) > max_raw_bytes) {
    ESP_LOGW(kLogTag, "reply of %lld bytes is over the %u byte stream limit", static_cast<long long>(content_length),
             static_cast<unsigned>(max_raw_bytes));
    return too_large;
  }
  // PSRAM (a block of 4096 bytes would otherwise be internal), internal RAM only when PSRAM is full; plain free takes a
  // block from either heap.
  void* chunk_block = heap_caps_malloc(kReadChunkBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (chunk_block == nullptr) chunk_block = std::malloc(kReadChunkBytes);
  const std::unique_ptr<char, decltype(&std::free)> chunk(static_cast<char*>(chunk_block), &std::free);
  if (chunk == nullptr) {
    ESP_LOGW(kLogTag, "streamed reply dropped: low memory");
    return too_large;
  }
  std::string body;
  size_t raw_bytes = 0;
  bool is_first = true;
  for (;;) {
    const int timeout_ms = get_step_timeout_ms(deadline_ms);
    if (timeout_ms == 0) {
      ESP_LOGW(kLogTag, "reply too slow: %u bytes in %d s", static_cast<unsigned>(raw_bytes),
               static_cast<int>(kRequestTimeoutMs / 1000));
      return std::unexpected(Error::network_unreachable);
    }
    esp_http_client_set_timeout_ms(client, timeout_ms);
    const int read_bytes = esp_http_client_read(client, chunk.get(), static_cast<int>(kReadChunkBytes));
    if (read_bytes < 0) return std::unexpected(Error::network_unreachable);
    if (read_bytes == 0) break;
    raw_bytes += static_cast<size_t>(read_bytes);
    if (raw_bytes > max_raw_bytes) {
      ESP_LOGW(kLogTag, "streamed reply over the %u byte limit", static_cast<unsigned>(max_raw_bytes));
      return too_large;
    }
    const size_t needed_bytes = body.size() + static_cast<size_t>(read_bytes) + kChunkSpareBytes;
    if (needed_bytes > body.capacity()) {
      const size_t doubled_bytes =
          std::min<size_t>(body.capacity() * 2, request.max_bytes + kReadChunkBytes + kChunkSpareBytes);
      if (!reserve_body(body, std::max({needed_bytes, doubled_bytes, kFirstStreamedBytes}))) return too_large;
    }
    request.on_chunk(std::string_view(chunk.get(), static_cast<size_t>(read_bytes)), is_first, body);
    is_first = false;
    if (body.size() > request.max_bytes) {
      ESP_LOGW(kLogTag, "kept reply over the %u byte limit (%u B read)", static_cast<unsigned>(request.max_bytes),
               static_cast<unsigned>(raw_bytes));
      return too_large;
    }
  }
  if (!esp_http_client_is_complete_data_received(client)) {
    return std::unexpected(Error::network_unreachable);  // the connection ended early
  }
  // Only trip replies stream today (sl::SlTransitSource::send_trips); the board's size log for them.
  ESP_LOGI(kLogTag, "trips raw %u B kept %u B", static_cast<unsigned>(raw_bytes), static_cast<unsigned>(body.size()));
  return body;
}

// The method and the two headers that depend on the request. A kept connection holds the last request's headers, so
// each one is set or deleted every time. False when a header cannot be stored (no memory).
bool set_request_head(esp_http_client_handle_t client, const HttpRequest& request) {
  switch (request.method) {
    case HttpMethod::get:
      esp_http_client_set_method(client, HTTP_METHOD_GET);
      break;
    case HttpMethod::post:
      esp_http_client_set_method(client, HTTP_METHOD_POST);
      break;
    case HttpMethod::put:
      esp_http_client_set_method(client, HTTP_METHOD_PUT);
      break;
  }
  if (request.bearer_token.empty()) {
    esp_http_client_delete_header(client, "Authorization");
  } else {
    const std::string value = "Bearer " + request.bearer_token;
    if (esp_http_client_set_header(client, "Authorization", value.c_str()) != ESP_OK) return false;
  }
  if (request.body.empty()) {
    esp_http_client_delete_header(client, "Content-Type");
  } else if (esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK) {
    return false;
  }
  return true;
}

// Writes the whole request body before the deadline (a write may take less than it is given).
bool write_body(esp_http_client_handle_t client, std::string_view body, int64_t deadline_ms) {
  while (!body.empty()) {
    const int timeout_ms = get_step_timeout_ms(deadline_ms);
    if (timeout_ms == 0) return false;
    esp_http_client_set_timeout_ms(client, timeout_ms);
    const size_t chunk_bytes = std::min(body.size(), kReadChunkBytes);
    const int written_bytes = esp_http_client_write(client, body.data(), static_cast<int>(chunk_bytes));
    if (written_bytes <= 0) return false;
    body.remove_prefix(static_cast<size_t>(written_bytes));
  }
  return true;
}

// One request over `connection` (worker task). A failed step closes the connection; so does a server's
// `Connection: close`. A reply read to its end keeps it open.
Result<HttpResponse> exchange(Connection& connection, const HttpRequest& request, int64_t deadline_ms) {
  esp_http_client_handle_t client = connection.client;
  const auto close = [&connection] {
    esp_http_client_close(connection.client);
    connection.is_open = false;
  };
  if (esp_http_client_set_url(client, request.url.c_str()) != ESP_OK) {
    close();
    return std::unexpected(Error::network_unreachable);  // a URL it cannot parse
  }
  connection.headers = {};
  if (!set_request_head(client, request)) {
    close();
    return std::unexpected(Error::network_unreachable);
  }
  const int timeout_ms = get_step_timeout_ms(deadline_ms);
  if (timeout_ms == 0) return std::unexpected(Error::network_unreachable);
  esp_http_client_set_timeout_ms(client, timeout_ms);

  const bool was_open = connection.is_open;
  const int64_t open_start_ms = get_now_ms();
  if (esp_http_client_open(client, static_cast<int>(request.body.size())) != ESP_OK) {
    const Error error = to_connect_error(client);
    close();
    return std::unexpected(error);
  }
  connection.is_open = true;
  if (!was_open) {
    const std::string_view host = get_host(connection.origin);
    ESP_LOGI(kLogTag, "%.*s connected in %d ms", static_cast<int>(host.size()), host.data(),
             static_cast<int>(get_now_ms() - open_start_ms));
  }
  if (!write_body(client, request.body, deadline_ms)) {
    close();
    return std::unexpected(Error::network_unreachable);
  }
  // The round trip starts once the request is written: the server's Date is sent during the header wait, so DNS, TCP
  // and the TLS handshake of a new connection must not count (ClockService adds half of it).
  const int64_t sent_ms = get_now_ms();
  const int headers_timeout_ms = get_step_timeout_ms(deadline_ms);
  if (headers_timeout_ms == 0) {
    close();
    return std::unexpected(Error::network_unreachable);
  }
  esp_http_client_set_timeout_ms(client, headers_timeout_ms);
  const int64_t content_length = esp_http_client_fetch_headers(client);
  if (content_length < 0) {
    close();
    return std::unexpected(Error::network_unreachable);
  }

  HttpResponse response;
  response.status_code = esp_http_client_get_status_code(client);
  const int64_t headers_at_ms = get_now_ms();
  response.round_trip_ms = headers_at_ms - sent_ms;
  response.received_uptime_ms = headers_at_ms;
  response.date_header = std::move(connection.headers.date);
  response.retry_after_s = connection.headers.retry_after_s;
  response.server_time_ms = connection.headers.server_time_ms;
  const bool is_success = response.status_code >= 200 && response.status_code < 300;
  const bool has_no_body = response.status_code == 204 || response.status_code == 304;
  if (has_no_body || (content_length == 0 && connection.headers.has_content_length)) {
    // An empty body: esp_http_client takes it for a chunked one, whose read would wait for the timeout.
  } else {
    auto body = request.on_chunk ? read_streamed_body(client, content_length, request, deadline_ms)
                                 : read_body(client, content_length, request.max_bytes, deadline_ms);
    if (!body) {
      close();
      if (is_success) return std::unexpected(body.error());
      return response;  // the status says what happened; its body is lost
    }
    response.body = std::move(*body);
  }
  if (connection.headers.is_connection_close) close();
  return response;
}

// Sends one request and waits for the whole reply (worker task). A kept connection the server has closed meanwhile
// fails at once; then the request goes once more on a new one.
Result<HttpResponse> send_blocking_request(Connections& connections, const HttpRequest& request) {
  const int64_t deadline_ms = get_now_ms() + kRequestTimeoutMs;
  for (int attempt = 0;; ++attempt) {
    Connection* connection = connections.get(request.url);
    if (connection == nullptr) return std::unexpected(Error::network_unreachable);  // a URL it cannot parse
    const bool was_open = connection->is_open;
    Result<HttpResponse> result = exchange(*connection, request, deadline_ms);
    connection->last_used_ms = get_now_ms();
    const bool is_stale = !result && was_open && result.error() == Error::network_unreachable;
    if (!connection->is_open) connections.drop(*connection);
    if (is_stale && attempt == 0 && get_step_timeout_ms(deadline_ms) > 0) {
      ESP_LOGI(kLogTag, "kept connection closed by the server; again on a new one");
      continue;
    }
    return result;
  }
}

}  // namespace

EspHttpClient::EspHttpClient() {
  // At debug level ESP-IDF prints every request header, the Authorization header with the bearer token among them, and
  // the log hook keeps lines in the log ring. Held at INFO here: the build's log level is a local setting (sdkconfig).
  hold_secret_log_tags();
  if (xTaskCreatePinnedToCore(on_worker_started, "http", kWorkerStackBytes, this, kWorkerPriority, &worker_task_,
                              kWorkerCore) != pdPASS) {
    worker_task_ = nullptr;
    ESP_LOGE(kLogTag, "worker task not created; every request will fail");
  }
}

void EspHttpClient::send_request(HttpRequest request, std::function<void(Result<HttpResponse>)> on_reply) {
  if (worker_task_ == nullptr) {
    on_reply(std::unexpected(Error::network_unreachable));  // on_reply only parses and posts: safe here too
    return;
  }
  {
    const std::lock_guard lock(queue_mutex_);
    auto& queue = request.priority == HttpPriority::interactive ? interactive_requests_ : background_requests_;
    queue.push_back({std::move(request), std::move(on_reply)});
  }
  xTaskNotifyGive(worker_task_);
}

uint32_t EspHttpClient::get_stack_unused_bytes() const {
  return worker_task_ == nullptr ? 0 : static_cast<uint32_t>(uxTaskGetStackHighWaterMark(worker_task_));
}

// The next request to send: interactive first, then background, each in order; an unwanted one is dropped unsent
// (its is_wanted() is asked outside the lock).
bool EspHttpClient::take_next_request(PendingRequest& next) {
  for (;;) {
    {
      const std::lock_guard lock(queue_mutex_);
      auto& queue = !interactive_requests_.empty() ? interactive_requests_ : background_requests_;
      if (queue.empty()) return false;
      next = std::move(queue.front());
      queue.pop_front();
    }
    if (!next.request.is_wanted || next.request.is_wanted()) return true;
    next = {};
  }
}

void EspHttpClient::on_worker_started(void* arg) { static_cast<EspHttpClient*>(arg)->run_worker(); }

void EspHttpClient::run_worker() {
  Connections connections;
  // When the last request to each gap key ended (SL answers 429 to requests in quick succession, over its hosts).
  std::vector<std::pair<std::string, int64_t>> last_ended_ms;
  uint32_t logged_stack_bytes = kWorkerStackBytes;
  for (;;) {
    PendingRequest next;
    while (take_next_request(next)) {
      const std::string host{get_host(next.request.url)};
      const std::string_view gap_key = get_request_gap_key(get_origin(next.request.url));
      auto last = std::ranges::find_if(last_ended_ms, [&](const auto& entry) { return entry.first == gap_key; });
      const int64_t gap_wait_ms = get_request_gap_wait_ms(
          last == last_ended_ms.end() ? std::nullopt : std::optional<int64_t>(last->second), get_now_ms());
      if (gap_wait_ms > 0) vTaskDelay(pdMS_TO_TICKS(gap_wait_ms));
      Result<HttpResponse> result = send_blocking_request(connections, next.request);
      if (last == last_ended_ms.end()) {
        last_ended_ms.emplace_back(std::string(gap_key), get_now_ms());
      } else {
        last->second = get_now_ms();
      }
      const int32_t status = result ? result->status_code : 0;
      const std::optional<int32_t> retry_after_s = result ? result->retry_after_s : std::nullopt;
      const size_t body_bytes = result ? result->body.size() : 0;
      const std::optional<Error> error = result ? std::nullopt : std::optional<Error>(result.error());
      const int64_t parse_start_ms = get_now_ms();
      next.on_reply(std::move(result));  // parses, then posts to the main loop
      const int64_t parse_ms = get_now_ms() - parse_start_ms;
      if (error) {
        ESP_LOGI(kLogTag, "%s failed: %s", host.c_str(), to_error_name(*error).data());
      } else if (status == 429) {
        char retry_after[24] = "none";
        if (retry_after_s) std::snprintf(retry_after, sizeof(retry_after), "%d s", static_cast<int>(*retry_after_s));
        ESP_LOGI(kLogTag, "%s %d %u B, parse %d ms, Retry-After %s", host.c_str(), static_cast<int>(status),
                 static_cast<unsigned>(body_bytes), static_cast<int>(parse_ms), retry_after);
      } else {
        ESP_LOGI(kLogTag, "%s %d %u B, parse %d ms", host.c_str(), static_cast<int>(status),
                 static_cast<unsigned>(body_bytes), static_cast<int>(parse_ms));
      }
      const uint32_t unused_bytes = get_stack_unused_bytes();
      if (unused_bytes + kStackLogStepBytes <= logged_stack_bytes) {
        logged_stack_bytes = unused_bytes;
        ESP_LOGI(kLogTag, "worker stack: %u of %u B never used", static_cast<unsigned>(unused_bytes),
                 static_cast<unsigned>(kWorkerStackBytes));
      }
      next = {};
    }
    const std::optional<int64_t> idle_wait_ms = connections.close_idle(get_now_ms());
    const TickType_t wait = idle_wait_ms ? pdMS_TO_TICKS(std::max<int64_t>(*idle_wait_ms, 1)) : portMAX_DELAY;
    ulTaskNotifyTake(pdTRUE, wait);  // until send_request queues one, or a kept connection's time is up
  }
}

}  // namespace shared
