#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "shared/port/http_client.h"

// Models the HttpClient contract. send_request queues the request. dispatch_next() is the worker taking one: it
// drops queued requests whose is_wanted() is false (unsent, counted in dropped_count), then sends the first interactive
// one, else the first background one (FIFO within a priority); the sent request goes to `sent` and is in flight.
// answer(index, ...) delivers the reply of a sent request, always (an in-flight request is never dropped); a body over
// max_bytes cannot be read: too_large for a 2xx, else the status with an empty body. A request with on_chunk gets the
// whole body as one first chunk: a body over max_raw_bytes cannot be read either, else the kept body is the reply's and
// max_bytes caps it. A bad or repeated index fails the test.
// With hold_queue false (default) send_request dispatches at once, so `sent` fills as the code under test sends.
class FakeHttpClient final : public shared::HttpClient {
 public:
  bool hold_queue = false;
  std::vector<shared::HttpRequest> sent;
  size_t dropped_count = 0;

  void send_request(shared::HttpRequest request, std::function<void(shared::Result<shared::HttpResponse>)> on_reply) override {
    queue_.push_back({std::move(request), std::move(on_reply)});
    if (!hold_queue) {
      while (dispatch_next()) {
      }
    }
  }

  // false when nothing is left to send.
  bool dispatch_next() {
    for (size_t i = 0; i < queue_.size();) {
      if (queue_[i].request.is_wanted && !queue_[i].request.is_wanted()) {
        queue_.erase(queue_.begin() + static_cast<std::ptrdiff_t>(i));
        ++dropped_count;
      } else {
        ++i;
      }
    }
    if (queue_.empty()) return false;
    size_t pick = 0;
    for (size_t i = 0; i < queue_.size(); ++i) {
      if (queue_[i].request.priority == shared::HttpPriority::interactive) {
        pick = i;
        break;
      }
    }
    Queued item = std::move(queue_[pick]);
    queue_.erase(queue_.begin() + static_cast<std::ptrdiff_t>(pick));
    sent.push_back(std::move(item.request));
    replies_.push_back(std::move(item.on_reply));
    return true;
  }

  size_t get_queued_count() const { return queue_.size(); }

  void answer(size_t index, shared::Result<shared::HttpResponse> result) {
    if (index >= replies_.size() || !replies_[index]) {
      FAIL("FakeHttpClient::answer: request " << index << " was not sent or is already answered");
    }
    const shared::HttpRequest& request = sent[index];
    if (result) {
      bool is_unreadable = false;
      if (request.on_chunk) {
        is_unreadable = request.max_raw_bytes != 0 && result->body.size() > request.max_raw_bytes;
        if (!is_unreadable) {
          std::string kept;
          request.on_chunk(result->body, true, kept);
          result->body = std::move(kept);
        }
      }
      if (is_unreadable || (request.max_bytes != 0 && result->body.size() > request.max_bytes)) {
        if (result->status_code >= 200 && result->status_code < 300) {
          result = std::unexpected(shared::Error::too_large);
        } else {
          result->body.clear();
        }
      }
    }
    auto reply = std::move(replies_[index]);
    replies_[index] = nullptr;
    reply(std::move(result));
  }

 private:
  struct Queued {
    shared::HttpRequest request;
    std::function<void(shared::Result<shared::HttpResponse>)> on_reply;
  };
  std::vector<Queued> queue_;
  std::vector<std::function<void(shared::Result<shared::HttpResponse>)>> replies_;
};
