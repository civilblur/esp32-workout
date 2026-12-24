#include "doctest/doctest.h"
#include "fakes/fake_clock.h"
#include "fakes/fake_http_client.h"
#include "fakes/fake_scheduler.h"
#include "fakes/memory_kv_store.h"

TEST_CASE("post_job runs on the next run_due") {
  FakeScheduler s;
  int n = 0;
  s.post_job([&] { ++n; });
  CHECK(n == 0);
  s.run_due();
  CHECK(n == 1);
}

TEST_CASE("a delayed job waits for advance_ms") {
  FakeScheduler s;
  int n = 0;
  s.post_delayed_job(500, [&] { ++n; });
  s.advance_ms(499);
  CHECK(n == 0);
  s.advance_ms(1);
  CHECK(n == 1);
  CHECK(s.get_pending_count() == 0);
}

TEST_CASE("run_due leaves a job posted by a job for the next call") {
  FakeScheduler s;
  int n = 0;
  s.post_job([&] {
    ++n;
    s.post_job([&] { ++n; });
  });
  s.run_due();
  CHECK(n == 1);
  CHECK(s.get_pending_count() == 1);
  s.run_due();
  CHECK(n == 2);
}

TEST_CASE("a job that re-posts itself does not hang advance_ms") {
  FakeScheduler s;
  int n = 0;
  std::function<void()> again = [&] {
    ++n;
    s.post_job(again);
  };
  s.post_job(again);
  s.advance_ms(10);
  CHECK(n == 1);
}

TEST_CASE("kv store, clock") {
  MemoryKvStore kv;
  CHECK(kv.read_string("k").error() == shared::Error::not_found);
  CHECK(kv.write_string("k", "v").has_value());
  CHECK(kv.get_write_count() == 1);
  CHECK(kv.erase_all_keys().has_value());
  CHECK(kv.read_string("k").error() == shared::Error::not_found);
  FakeClock clock;
  clock.advance_s(2);
  CHECK(clock.get_unix_s() == 2);
  CHECK(clock.get_uptime_ms() == 2000);
}

namespace {
shared::HttpRequest make_request(const char* url, shared::HttpPriority priority, size_t max_bytes = 0,
                                 std::function<bool()> is_wanted = {}) {
  return {.url = url, .max_bytes = max_bytes, .priority = priority, .is_wanted = std::move(is_wanted)};
}
}  // namespace

TEST_CASE("http fake: sends at once unless the queue is held") {
  FakeHttpClient http;
  int status = 0;
  http.send_request({.url = "u"}, [&](shared::Result<shared::HttpResponse> r) { status = r->status_code; });
  REQUIRE(http.sent.size() == 1);
  http.answer(0, shared::HttpResponse{.status_code = 200});
  CHECK(status == 200);
}

TEST_CASE("http fake: interactive goes before background, FIFO within a priority") {
  FakeHttpClient http;
  http.hold_queue = true;
  auto ignore = [](shared::Result<shared::HttpResponse>) {};
  http.send_request(make_request("b1", shared::HttpPriority::background), ignore);
  http.send_request(make_request("b2", shared::HttpPriority::background), ignore);
  http.send_request(make_request("i1", shared::HttpPriority::interactive), ignore);
  http.send_request(make_request("i2", shared::HttpPriority::interactive), ignore);
  while (http.dispatch_next()) {
  }
  REQUIRE(http.sent.size() == 4);
  CHECK(http.sent[0].url == "i1");
  CHECK(http.sent[1].url == "i2");
  CHECK(http.sent[2].url == "b1");
  CHECK(http.sent[3].url == "b2");
}

TEST_CASE("http fake: a queued request that is no longer wanted is dropped unsent; an in-flight one is delivered") {
  FakeHttpClient http;
  http.hold_queue = true;
  bool wanted = true;
  int replies = 0;
  auto count = [&](shared::Result<shared::HttpResponse>) { ++replies; };
  http.send_request(make_request("a", shared::HttpPriority::background, 0, [&] { return wanted; }), count);
  http.send_request(make_request("b", shared::HttpPriority::background, 0, [&] { return wanted; }), count);
  CHECK(http.dispatch_next());  // "a" is now in flight
  wanted = false;
  CHECK_FALSE(http.dispatch_next());  // "b" is dropped
  CHECK(http.dropped_count == 1);
  REQUIRE(http.sent.size() == 1);
  http.answer(0, shared::HttpResponse{.status_code = 200});  // in flight: delivered although unwanted now
  CHECK(replies == 1);
}

TEST_CASE("http fake: a body over max_bytes is too_large") {
  FakeHttpClient http;
  shared::Result<shared::HttpResponse> got = shared::HttpResponse{};
  http.send_request(make_request("u", shared::HttpPriority::background, 4), [&](shared::Result<shared::HttpResponse> r) { got = std::move(r); });
  http.answer(0, shared::HttpResponse{.status_code = 200, .body = "12345"});
  CHECK(got.error() == shared::Error::too_large);
}

TEST_CASE("fakes.http_request_keeps_method_body_and_token") {
  FakeHttpClient http;
  int32_t status = 0;
  std::string body;
  http.send_request({.url = "u", .max_bytes = 64, .method = shared::HttpMethod::post, .body = R"({"a":1})", .bearer_token = "t"},
                    [&](shared::Result<shared::HttpResponse> r) {
                      status = r->status_code;
                      body = r->body;
                    });
  REQUIRE(http.sent.size() == 1);
  CHECK(http.sent[0].method == shared::HttpMethod::post);
  CHECK(http.sent[0].body == R"({"a":1})");
  CHECK(http.sent[0].bearer_token == "t");
  http.answer(0, shared::HttpResponse{.status_code = 422, .body = R"({"error":"x"})"});
  CHECK(status == 422);
  CHECK(body == R"({"error":"x"})");
}

TEST_CASE("fakes.http_error_body_over_max_bytes_keeps_the_status") {
  FakeHttpClient http;
  shared::Result<shared::HttpResponse> got = shared::HttpResponse{};
  http.send_request(make_request("u", shared::HttpPriority::background, 4),
                    [&](shared::Result<shared::HttpResponse> r) { got = std::move(r); });
  http.answer(0, shared::HttpResponse{.status_code = 401, .body = "12345"});
  REQUIRE(got.has_value());
  CHECK(got->status_code == 401);
  CHECK(got->body.empty());
}
