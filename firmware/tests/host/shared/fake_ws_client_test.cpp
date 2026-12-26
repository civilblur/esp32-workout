#include <cstdint>
#include <string>

#include "doctest/doctest.h"
#include "fakes/fake_ws_client.h"

TEST_CASE("fake_ws: start_socket records the URL and the bearer token, send_text the messages") {
  FakeWsClient fake;
  shared::WsClient& socket = fake;
  socket.start_socket("ws://h/x", "tok");
  CHECK(fake.started_url == "ws://h/x");
  CHECK(fake.bearer_token == "tok");
  CHECK(fake.is_open);
  socket.send_text("hello");
  REQUIRE(fake.sent_texts.size() == 1);
  CHECK(fake.sent_texts[0] == "hello");
  socket.stop_socket();
  CHECK_FALSE(fake.is_open);
  socket.start_socket("ws://h/y");
  CHECK(fake.bearer_token.empty());
}

TEST_CASE("fake_ws: open, receive, close and refuse reach the callbacks") {
  FakeWsClient fake;
  int32_t opened = 0;
  std::string received;
  int32_t close_code = 0;
  int32_t closed = 0;
  int32_t refused_status = 0;
  fake.on_socket_opened = [&] { ++opened; };
  fake.on_text_received = [&](std::string_view text) { received = text; };
  fake.on_socket_closed = [&](int32_t code) {
    close_code = code;
    ++closed;
  };
  fake.on_upgrade_refused = [&](int32_t status) { refused_status = status; };

  fake.start_socket("ws://h/x", "tok");
  fake.open();
  CHECK(opened == 1);
  fake.receive("{}");
  CHECK(received == "{}");
  fake.close(4401);
  CHECK(close_code == 4401);
  CHECK_FALSE(fake.is_open);

  fake.start_socket("ws://h/x", "tok");
  fake.refuse(401);
  CHECK(refused_status == 401);
  CHECK(closed == 1);  // the close above: a refused upgrade ends with on_upgrade_refused alone
  CHECK_FALSE(fake.is_open);
}
