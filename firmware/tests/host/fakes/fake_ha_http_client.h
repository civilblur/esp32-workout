// Copied from esp32-music-display tests/host/fakes/fake_http_client.h at a4cb6b61; changed: renamed FakeHaHttpClient (this repo's FakeHttpClient fakes shared::HttpClient)
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "home_assistant/port/http_client.h"

// home_assistant::HttpClient that keeps every request until the test answers it.
class FakeHaHttpClient final : public home_assistant::HttpClient {
 public:
  struct PendingRequest {
    home_assistant::HttpRequest request;
    std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done;
    home_assistant::BodyStreamCallback on_body_streamed;  // set for send_streamed_request
  };

  std::vector<PendingRequest> pending;

  void send_request(home_assistant::HttpRequest request,
                    std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) override {
    pending.push_back({std::move(request), std::move(on_done), {}});
  }

  void send_streamed_request(home_assistant::HttpRequest request, home_assistant::BodyStreamCallback on_body_streamed,
                             std::function<void(shared::Result<home_assistant::HttpResponse>)> on_done) override {
    pending.push_back({std::move(request), std::move(on_done), std::move(on_body_streamed)});
  }

  // Answers request `index` with a status and body. The request stays in `pending`, so indexes do not shift.
  void send_reply(size_t index, int status, std::string body) {
    home_assistant::HttpResponse response{status, std::vector<uint8_t>(body.begin(), body.end())};
    take_on_done(index)(std::move(response));
  }

  // Fails request `index` with a transport error.
  void send_failure(size_t index, shared::Error error) { take_on_done(index)(std::unexpected(error)); }

 private:
  // The callback of request `index`, cleared in `pending` so a second answer fails loudly.
  std::function<void(shared::Result<home_assistant::HttpResponse>)> take_on_done(size_t index) {
    auto on_done = std::move(pending.at(index).on_done);
    pending.at(index).on_done = nullptr;
    return on_done;
  }
};
