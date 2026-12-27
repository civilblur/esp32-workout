#pragma once
// The changes channel (GLOSSARY "Changes channel") on the main loop: a WebSocket to the paired server that says which
// change number the server is at, so sync pulls at once. It runs from start() while the device is paired and the link
// is up, and nothing waits for it (D3): without it the scheduled cycle carries on. A drop or a refusal is tried again
// after kChannelReconnectDelaysMs; a refused token (401 on the upgrade, or close 4401) stops it until the next pairing
// and has sync ask the server, which reads the 401. Feature doc: docs/features/sync.md.
//
// Logs only its four short lines: never the URL, the server's address or the token.

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

#include "shared/port/scheduler.h"
#include "shared/port/ws_client.h"
#include "sync/model/changes_message.h"
#include "sync/service/sync_service.h"

namespace server_sync {

// The waits before reconnects 1, 2, 3 …; a message starts them over. Link up: the first.
inline constexpr std::array<uint32_t, 6> kChannelReconnectDelaysMs = {1000, 2000, 4000, 8000, 16000, 30000};
inline constexpr int32_t kChannelRevokedCloseCode = 4401;

class ChangesChannel {
 public:
  // Takes ws's callbacks. get_target: nothing while not paired; asked before each connect.
  ChangesChannel(shared::WsClient& ws, SyncService& sync, shared::Scheduler& scheduler,
                 std::function<std::optional<ChannelTarget>()> get_target);
  ~ChangesChannel();
  ChangesChannel(const ChangesChannel&) = delete;
  ChangesChannel& operator=(const ChangesChannel&) = delete;

  void start();  // nothing connects before this (a safe start never calls it)
  void stop();   // closes; the link is taken as down until told again
  void set_link_up(bool is_up);
  void on_paired();    // a new pairing: connects with its target, also after a refused token
  void on_unpaired();  // the token or the address is gone: closes

  // Each message's server time, for the clock (round trip 0: it has none).
  std::function<void(int64_t unix_ms, int64_t round_trip_ms)> on_server_time;
  std::function<void(std::string_view)> log;

 private:
  void connect();
  void close_socket();  // and drops a waiting reconnect
  void schedule_connect();
  void apply_text(std::string_view text);
  void apply_finished(bool is_token_refused);
  void write_log(std::string_view line) const;

  shared::WsClient& ws_;
  SyncService& sync_;
  shared::Scheduler& scheduler_;
  std::function<std::optional<ChannelTarget>()> get_target_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  bool is_started_ = false;
  bool is_link_up_ = false;
  bool is_token_refused_ = false;  // until on_paired()
  bool is_socket_started_ = false;
  size_t attempt_count_ = 0;       // reconnects since the last message, for backoff
  uint32_t schedule_number_ = 0;   // a scheduled connect whose number is no longer this one does nothing
};

}  // namespace server_sync
