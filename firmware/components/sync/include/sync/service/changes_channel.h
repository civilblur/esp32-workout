#pragma once
// The changes channel (GLOSSARY "Changes channel") on the main loop: a WebSocket to the paired server that says which
// change number the server is at, so sync pulls at once. It runs from start() while the device is paired and the link
// is up, and nothing waits for it (D3): without it the scheduled cycle carries on. A drop or a refusal is tried again
// after kChannelReconnectDelaysMs; a refused token (401 on the upgrade, or close 4401) stops it until the next pairing
// and has sync ask the server, which reads the 401. A message only says how far the server is: its time never reaches
// the clock (the pull's reply brings the time, checked). Feature doc: docs/features/sync.md.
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

// The waits before reconnects 1, 2, 3 …; a connection open for kChannelStableOpenMs starts them over. Link up: the
// first.
inline constexpr std::array<uint32_t, 6> kChannelReconnectDelaysMs = {1000, 2000, 4000, 8000, 16000, 30000};
inline constexpr uint32_t kChannelStableOpenMs = 30'000;  // one server ping interval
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

  std::function<void(std::string_view)> log;
  // A `live` message (the stream asks for them with ?live=1): the server's live session state.
  std::function<void(session::LiveState)> on_live;
  // The stream opened (true) or ended (false).
  std::function<void(bool is_open)> on_open_changed;

 private:
  void connect();
  void close_socket();  // and drops a waiting reconnect
  void schedule_connect();        // after the next backoff delay
  void schedule_first_connect();  // link up: after the first delay, the backoff not begun
  void apply_opened();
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
  size_t attempt_count_ = 0;       // reconnects since the last stable connection, for backoff
  uint32_t socket_number_ = 0;     // moves as a socket starts and ends: names the one still open
  uint32_t schedule_number_ = 0;   // a scheduled connect whose number is no longer this one does nothing
};

}  // namespace server_sync
