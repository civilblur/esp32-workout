#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "shared/model/error.h"

namespace shared {

enum class HttpPriority { interactive, background };

enum class HttpMethod { get, post, put };

struct HttpRequest {
  std::string url;
  size_t max_bytes = 0;  // a body over this is too_large (with on_chunk: the kept body)
  HttpPriority priority = HttpPriority::background;
  std::function<bool()> is_wanted;  // empty: always; a queued request whose is_wanted() is false is dropped unsent
  // A streamed body: each chunk as it arrives, to append what it keeps of it to `body` (the response's body). is_first:
  // the first chunk of an attempt (a retried request starts again: reset any state). Every status's body is streamed,
  // an error body too. Runs on the HTTP worker. Empty: the whole body is kept.
  std::function<void(std::string_view chunk, bool is_first, std::string& body)> on_chunk;
  size_t max_raw_bytes = 0;  // with on_chunk: the raw stream over this is too_large (0: no cap)
  HttpMethod method = HttpMethod::get;
  std::string body;          // sent with Content-Type: application/json when not empty
  std::string bearer_token;  // sent as Authorization: Bearer <token> when not empty; a secret, never logged
};

struct HttpResponse {
  int32_t status_code = 0;
  std::string body;
  std::string date_header;
  std::optional<int32_t> retry_after_s;
  int64_t round_trip_ms = 0;  // from the request written to the headers read: no connect or TLS handshake in it
  // Uptime (ms) when the headers were read, where the adapter knows it: a server time is dated by it, not by when the
  // main loop got to the reply (reading the body and the queue would otherwise lag the clock).
  std::optional<int64_t> received_uptime_ms{};
  std::optional<int64_t> server_time_ms{};  // X-Server-Time-Ms (workoutd): Unix ms as the reply left
};

// Any status is a response (Result holds an error only when no response arrived), with its body, capped by max_bytes. A
// 2xx body that cannot be read is an error (too_large, network_unreachable); any other status is then still the
// response, with an empty body. Interactive requests go before background ones. on_reply runs on the HTTP worker on the
// device (inline in fakes): it may only parse and then Scheduler::post_job.
class HttpClient {
 public:
  virtual ~HttpClient() = default;
  virtual void send_request(HttpRequest request, std::function<void(Result<HttpResponse>)> on_reply) = 0;
};

}  // namespace shared
