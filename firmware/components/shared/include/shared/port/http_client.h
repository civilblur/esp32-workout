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

struct HttpRequest {
  std::string url;
  size_t max_bytes = 0;  // a body over this is too_large (with on_chunk: the kept body)
  HttpPriority priority = HttpPriority::background;
  std::function<bool()> is_wanted;  // empty: always; a queued request whose is_wanted() is false is dropped unsent
  // A streamed body: each chunk as it arrives, to append what it keeps of it to `body` (the response's body). is_first:
  // the first chunk of an attempt (a retried request starts again: reset any state). Runs on the HTTP worker. Empty:
  // the whole body is kept.
  std::function<void(std::string_view chunk, bool is_first, std::string& body)> on_chunk;
  size_t max_raw_bytes = 0;  // with on_chunk: the raw stream over this is too_large (0: no cap)
};

struct HttpResponse {
  int32_t status_code = 0;
  std::string body;
  std::string date_header;
  std::optional<int32_t> retry_after_s;
  int64_t round_trip_ms = 0;  // from the request written to the headers read: no connect or TLS handshake in it
};

// Any status is a response (Result holds an error only when no response arrived). Interactive requests go before
// background ones. on_reply runs on the HTTP worker on the device (inline in fakes): it may only parse and then
// Scheduler::post_job.
class HttpClient {
 public:
  virtual ~HttpClient() = default;
  virtual void send_request(HttpRequest request, std::function<void(Result<HttpResponse>)> on_reply) = 0;
};

}  // namespace shared
