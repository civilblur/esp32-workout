// Copied from esp32-music-display tests/host/fakes/fake_ws_client.h at a4cb6b61; changed: shared::WsClient; keeps the last URL and token, counts starts; open, close, refuse, receive
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/port/ws_client.h"

// WsClient that records what the code under test does. The test plays the server through open, receive, close, refuse.
class FakeWsClient final : public shared::WsClient {
 public:
  std::string started_url;  // of the last start_socket
  std::string bearer_token;
  size_t start_count = 0;  // start_socket calls
  std::vector<std::string> sent_texts;
  bool is_open = false;  // between start_socket and stop_socket, close or refuse

  void start_socket(std::string url, std::string token = {}) override {
    ++start_count;
    started_url = std::move(url);
    bearer_token = std::move(token);
    is_open = true;
  }
  void stop_socket() override { is_open = false; }
  void send_text(std::string text) override { sent_texts.push_back(std::move(text)); }

  void open() {
    if (on_socket_opened) on_socket_opened();
  }
  void close(int32_t close_code) {
    is_open = false;
    if (on_socket_closed) on_socket_closed(close_code);
  }
  void refuse(int32_t http_status) {
    is_open = false;
    if (on_upgrade_refused) on_upgrade_refused(http_status);
  }
  void receive(std::string_view text) {
    if (on_text_received) on_text_received(text);
  }
};
