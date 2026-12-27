// Copied from esp32-music-display components/home_assistant/include/home_assistant/adapter/esp_http_client_adapter.h at a4cb6b61; changed: Scheduler given; comment
#pragma once

// HttpClient over esp_http_client (device only): Home Assistant's own worker task `ha_http`, so a slow server never
// holds a Home Assistant request and the reverse (D3). Requests go in order; each result is posted to the main loop. A
// streamed body's callback runs on the worker, so it holds up later requests while it reads. Connect, write and each
// read wait at most 10 s, a streamed body 60 s in all. https verifies the server against the ESP-IDF certificate
// bundle. Redirects are not followed (a 3xx is a response), so a bearer token never goes to another host and nothing
// gets past HaService's outgoing gate. Headers, bodies and queries are never logged: they carry passwords and tokens.

#include <deque>
#include <functional>
#include <mutex>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "home_assistant/port/http_client.h"
#include "shared/port/scheduler.h"

namespace home_assistant {

class EspHttpClient final : public HttpClient {
 public:
  explicit EspHttpClient(shared::Scheduler& loop);  // starts the worker task; `loop` runs the on_done calls
  EspHttpClient(const EspHttpClient&) = delete;
  EspHttpClient& operator=(const EspHttpClient&) = delete;

  void send_request(HttpRequest request, std::function<void(shared::Result<HttpResponse>)> on_done) override;
  void send_streamed_request(HttpRequest request, BodyStreamCallback on_body_streamed,
                             std::function<void(shared::Result<HttpResponse>)> on_done) override;

 private:
  struct PendingRequest {
    HttpRequest request;
    BodyStreamCallback on_body_streamed;  // empty: the body is kept
    std::function<void(shared::Result<HttpResponse>)> on_done;
  };

  static void on_worker_started(void* arg);
  bool get_next_request(PendingRequest& next);

  shared::Scheduler& loop_;
  std::mutex queue_mutex_;
  std::deque<PendingRequest> pending_requests_;  // guarded by queue_mutex_
  TaskHandle_t worker_task_ = nullptr;
};

}  // namespace home_assistant
