#pragma once
// The simulator's changes channel socket: it connects nowhere; a scenario plays the server (open, deliver).

#include <cstdint>
#include <string>
#include <utility>

#include "shared/port/ws_client.h"

namespace demo {

class DemoWsClient final : public shared::WsClient {
 public:
  bool is_started = false;  // between start_socket and stop_socket

  void start_socket(std::string url, std::string bearer_token = {}) override {
    (void)bearer_token;  // a secret: not kept
    started_url = std::move(url);
    is_started = true;
  }
  void stop_socket() override { is_started = false; }
  void send_text(std::string) override {}

  // The server's part: the upgrade answered, then a message.
  void open() {
    if (is_started && on_socket_opened) on_socket_opened();
  }
  void deliver(const std::string& text) {
    if (is_started && on_text_received) on_text_received(text);
  }

  std::string started_url;
};

}  // namespace demo
