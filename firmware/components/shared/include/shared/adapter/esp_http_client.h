#pragma once
// shared::HttpClient over ESP-IDF's esp_http_client (device only; design "Tasks, cores and locking", "Request budget").
// Copied from esp32-music-display's home_assistant/adapter/esp_http_client_adapter. GET, POST or PUT, a JSON body and a
// bearer token as the request says; every status's body is read. One worker task (core 1, priority 3, 12 KB internal
// stack) sends one request at a time: interactive requests before background ones, and a queued request whose
// is_wanted() is false is dropped unsent (no reply). https verifies the server against the ESP-IDF CA bundle. Connect
// and each read wait at most 10 s, a whole request 20 s; a body over max_bytes is too_large; redirects are not followed
// (a 3xx is a response). One connection per host stays open 75 s after its last reply, so the 60 s refresh reuses it; a
// request to a host goes at least 1 s after the previous one to it ended (shared/model/request_gap.h). The reply's Date
// and Retry-After headers are read. on_reply runs on the worker (it parses, then posts to the main loop); the worker
// never takes the LVGL lock. Logs `http: <host> <status> <bytes> B, parse <ms> ms`: hosts only, never a path's query, a
// header, the token or a body.
#include <deque>
#include <functional>
#include <mutex>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "shared/port/http_client.h"

namespace shared {

class EspHttpClient final : public HttpClient {
 public:
  EspHttpClient();  // starts the worker task
  EspHttpClient(const EspHttpClient&) = delete;
  EspHttpClient& operator=(const EspHttpClient&) = delete;

  void send_request(HttpRequest request, std::function<void(Result<HttpResponse>)> on_reply) override;

  // The worker's stack never used so far, in bytes (the health line).
  uint32_t get_stack_unused_bytes() const;

 private:
  struct PendingRequest {
    HttpRequest request;
    std::function<void(Result<HttpResponse>)> on_reply;
  };

  static void on_worker_started(void* arg);
  void run_worker();
  bool take_next_request(PendingRequest& next);

  std::mutex queue_mutex_;
  std::deque<PendingRequest> interactive_requests_;  // guarded by queue_mutex_
  std::deque<PendingRequest> background_requests_;   // guarded by queue_mutex_
  TaskHandle_t worker_task_ = nullptr;
};

}  // namespace shared
