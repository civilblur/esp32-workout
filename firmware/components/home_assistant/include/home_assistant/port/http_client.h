// Copied from esp32-music-display components/home_assistant/include/home_assistant/port/http_client.h at a4cb6b61; changed: log_path
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "shared/model/error.h"

namespace home_assistant {

enum class HttpMethod { get, post };

struct HttpRequest {
  HttpMethod method = HttpMethod::get;
  std::string url;
  std::string content_type;  // empty for GET
  std::string bearer_token;  // empty: no Authorization header
  std::string body;
  size_t max_bytes = 0;  // a longer response body fails with too_large
  // What the client logs instead of the URL's path (model/http_log.h); empty: the path. Set where the path holds
  // something personal (a notify action's name).
  std::string log_path{};
};

struct HttpResponse {
  int status_code = 0;
  std::vector<uint8_t> body;
  // The reply's Date header as sent ("" = none), the time from sending to the headers, and the uptime when they
  // arrived: the server's time (parse_http_date, to_server_now_ms).
  std::string date_header{};
  int64_t headers_round_trip_ms = 0;
  int64_t headers_uptime_ms = 0;
};

// A response body read piece by piece as it arrives, never held whole (send_streamed_request).
class HttpBodyStream {
 public:
  virtual ~HttpBodyStream() = default;
  // The next body bytes into `buffer` (at most its size; fewer is not the end): the count, 0 at the end of the body,
  // or network_unreachable (connection lost or too slow) / too_large (past the request's max_bytes).
  virtual shared::Result<size_t> fetch_body_bytes(std::span<uint8_t> buffer) = 0;
};

// Reads a streamed body. Runs on the HTTP worker task, not the main loop: it must touch no service, model or screen.
using BodyStreamCallback = std::function<void(HttpBodyStream&)>;

// One HTTP request at a time on a worker task; `on_done` runs on the main loop. Any status code is a response;
// transport failures are network_unreachable, tls_rejected or too_large.
class HttpClient {
 public:
  virtual ~HttpClient() = default;
  virtual void send_request(HttpRequest request, std::function<void(shared::Result<HttpResponse>)> on_done) = 0;
  // As send_request, but a 2xx body is handed to `on_body_streamed` (on the worker task) instead of being kept; the
  // response's body is then empty. Other statuses are not streamed. A Content-Length over max_bytes is too_large
  // before anything is streamed.
  virtual void send_streamed_request(HttpRequest request, BodyStreamCallback on_body_streamed,
                                     std::function<void(shared::Result<HttpResponse>)> on_done) = 0;
};

}  // namespace home_assistant
