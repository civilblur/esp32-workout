// Copied from esp32-music-display components/home_assistant/include/home_assistant/service/ha_service.h at a4cb6b61; changed: shared::WsClient; log member; no pattern lock, `session` migration, templates, streamed resources, time zone, home location or server time; post_resource, log_out, the outgoing gate (server address), the message cap, the quiet window (is_resent); a failed login's LoginError; cancel_login
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "home_assistant/model/entity_table.h"
#include "shared/model/frame_assembler.h"
#include "home_assistant/model/ha_session.h"
#include "home_assistant/model/login_flow.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/port/ha_discovery.h"
#include "home_assistant/port/http_client.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "shared/port/ws_client.h"
#include "shared/service/outgoing_gate.h"

namespace home_assistant {

// The waits before reconnect attempts 1, 2, 3 …: 1, 2, 4, 8, 16, then 30 s. A refused token refresh waits the same.
inline constexpr std::array<uint32_t, 6> kReconnectDelaysMs = {1000, 2000, 4000, 8000, 16000, 30000};
// A WebSocket message is read only when one free block holds it plus this much (one trial allocation, never a heap
// walk); the longest one read is shared::kWsMessageMaxBytes
// (shared/model/frame_assembler.h). The token's refresh margin is
// kTokenRefreshMarginS (ha_session.h).
inline constexpr size_t kMessageSpareBytes = 64 * 1024;
// The quiet window (kHaQuietMs) is in home_assistant/port/ha_connection.h: other slices wait it out too.

enum class LoginOutcomeKind { needs_two_factor, logged_in, failed };

struct LoginOutcome {
  LoginOutcomeKind kind;
  LoginError error = {};  // set when failed (make_login_error)
};

// The home_assistant slice's public face: login, session tokens, the WebSocket connection and REST fetches.
// Runs on the main loop only. Stores the session (never the password) under keys `login` and `tokens` in `store`.
class HaService final : public HaConnection {
 public:
  HaService(HttpClient& http, shared::WsClient& ws, HaDiscovery& discovery, shared::KvStore& store,
            shared::Clock& clock, shared::Scheduler& scheduler);

  void fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done);  // delegates to HaDiscovery
  // Loads the saved login without connecting, so has_session() is right before Wi-Fi is up. start() calls it too.
  void read_stored_session();
  void start();  // reads the session; connects if present, else logged_out
  // Wi-Fi up (true) or down (false; default up). Up again: a reconnect waiting out its backoff runs in 1 s instead,
  // and the backoff starts over; a connection that lived through the drop is left alone.
  void set_network_up(bool is_up);
  void start_login(std::string ha_url_input, std::string username, std::string password);
  void send_two_factor_code(std::string code);
  // The owner left a login (‹ on the two-factor step, the page closed): a reply still on its way is dropped (stores no
  // tokens, changes no status) and the login's URL leaves the outgoing allowlist. A session already there stays.
  void cancel_login();
  // The user's log out: cancels a login in progress, erases the login and the tokens, stops the socket, logged_out.
  // An error means the store may still hold them (the tokens emptied if it could); the session is gone either way.
  shared::Result<void> erase_session();
  // LOG OUT: asks Home Assistant to revoke the refresh token (POST /auth/revoke; the reply is ignored, never waited
  // for), then erase_session() at once; its result.
  shared::Result<void> log_out();
  // The workout server's address (a URL or `host:port`; empty: none), the third entry of the outgoing allowlist.
  void set_server_address(std::string address) { server_address_ = std::move(address); }
  const std::string& get_server_address() const { return server_address_; }
  bool has_session() const;
  // The session's, else the saved login's (no tokens: the login form opens filled in).
  std::string get_username() const;
  std::string get_ha_url() const;
  // The URL of the login in progress (start_login, as made by make_ha_url): the owner's while it logs in (the
  // outgoing allowlist). Empty before any, and again after a failed login (but a wrong two-factor code, tried again),
  // cancel_login and erase_session.
  const std::string& get_login_ha_url() const { return login_ha_url_; }
  std::function<void(const LoginOutcome&)> on_login_outcome;
  std::function<void(std::string_view)> log;  // never given a password, token or reply body

  void start_entity_watch(std::string_view entity_id, EntityCallback on_change, std::string_view watcher = {}) override;
  void stop_entity_watch(std::string_view entity_id, std::string_view watcher = {}) override;
  // Only while connected (else network_unreachable at once); a call still waiting fails so when the socket drops.
  void send_service_call(const ServiceCall& call, DoneCallback on_done) override;
  // Both refuse a URL off the outgoing allowlist (outgoing_refused, nothing sent). A refresh they need while a refused
  // one backs off fails with network_unreachable, not sent.
  void fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) override;
  void post_resource(std::string path, std::string json_body, BytesCallback on_done,
                     std::string log_path = {}) override;
  HaStatus get_status() const override;

 private:
  void write_log(std::string_view line) const;
  void set_status(HaStatus status);
  // Tells on_status_changed the status pages see: connecting while `is_retrying_` is said as unreachable (R43).
  void report_status();
  // Ends the login (its flow and URL dropped) unless `is_code_retry`: a wrong two-factor code, tried again on the flow.
  void set_login_failed(shared::Error error, std::string_view error_code, bool is_code_retry = false);
  // `password` is held only until the credentials step is sent.
  void send_login_step(std::string body, std::string password);
  void apply_login_step(const LoginStep& step, std::string password);
  void send_code_exchange(std::string auth_code);
  shared::Result<void> write_checked(std::string_view key, const std::string& value);  // written and read back
  // A login's records. The caller erases the old tokens first, so they never sit next to another session's login.
  shared::Result<void> write_records(const HaSession& session);
  shared::Result<void> erase_stored_session();  // tokens that can't be erased are emptied
  void write_refreshed_tokens();  // same login: overwritten in place, the old tokens stay if it fails
  shared::Result<void> drop_session();          // logged out; a login in progress goes on (revocation)
  void fail_refresh_waiters();                  // the session they wait for is gone
  void start_connection();             // refreshes first when the token is stale
  void start_refreshed_connection();   // refreshes, then starts the socket
  void start_socket();
  void stop_socket();                  // also fails service calls still waiting for a result
  void post_reconnect_job();           // unreachable; retry after backoff
  // The backoff wait (replaces one still waiting); when it ends, reconnects if still unreachable.
  void post_backoff_job();
  uint32_t take_backoff_delay_ms();    // the next of kReconnectDelaysMs
  void start_token_refresh(DoneCallback on_done);
  void apply_refresh_reply(uint32_t session_count, shared::Result<HttpResponse> reply);
  void apply_ws_text(std::string_view text);
  void apply_socket_closed();
  void apply_entities_message(const cJSON& event);
  void send_entity_subscription();     // when connected: drop the old subscription, subscribe all watches
  int32_t make_message_id();
  shared::OutgoingAllowlist make_allowlist() const;  // Home Assistant's URL, a login in progress, the server
  // Through the outgoing gate: a refused URL fails with outgoing_refused, nothing sent. No bearer token added.
  void send_checked_request(HttpRequest request, std::function<void(shared::Result<HttpResponse>)> on_done);
  // Adds the bearer token (only for URLs on Home Assistant), refreshes a stale token first, and after a 401
  // refreshes and retries once. Before start(), waits for it.
  void send_authorized_request(HttpRequest request, bool can_refresh,
                               std::function<void(shared::Result<HttpResponse>)> on_done);
  // 401 (after the one refresh) or 403 → forbidden; any other non-2xx → remote_rejected.
  void send_fetch_request(HttpRequest request, BytesCallback on_done);

  HttpClient& http_;
  shared::WsClient& ws_;
  HaDiscovery& discovery_;
  shared::KvStore& store_;
  shared::Clock& clock_;
  shared::Scheduler& scheduler_;

  HaStatus status_ = HaStatus::logged_out;  // the connection's own state; the backoff job reads it
  HaStatus reported_status_ = HaStatus::logged_out;  // what get_status and on_status_changed say
  // An attempt failed since the last connect, boot, new login or Wi-Fi back: retries stay unreachable to the pages.
  bool is_retrying_ = false;
  std::optional<HaSession> session_;
  std::optional<HaLogin> saved_login_;  // the stored login, also without tokens
  uint32_t session_count_ = 0;  // bumped when the session is replaced or erased; stale replies are dropped
  uint32_t attempt_count_ = 0;  // connection attempts since the last success, for backoff
  uint32_t reconnect_token_ = 0;  // counted up by each backoff job posted: only the latest one runs
  bool is_reconnect_waiting_ = false;  // a backoff job is posted and has not run yet; no token refresh meanwhile
  bool is_network_up_ = true;
  // The socket's token came from a refresh since the last auth_ok: an auth_invalid now backs off (no refresh at once).
  bool is_auth_refreshed_ = false;
  std::vector<DoneCallback> refresh_waiters_;  // callers waiting for the token refresh in flight
  bool is_started_ = false;                     // start() ran (Wi-Fi is up); REST fetches wait for it
  std::vector<std::function<void()>> waiting_fetches_;  // REST fetches asked for before start(), sent by it

  bool is_socket_started_ = false;  // started by this service and not yet closed or stopped
  int32_t next_message_id_ = 1;     // per socket, from 1
  int32_t subscription_id_ = 0;     // id of the live subscribe_entities, 0 when none
  int64_t quiet_until_ms_ = 0;      // uptime; states before it are sent again
  std::map<int32_t, DoneCallback> pending_calls_;
  // Entity id → watcher → its callback. std::pmr, as the table: kept while connected (PSRAM on the device).
  std::pmr::map<std::pmr::string, std::pmr::map<std::pmr::string, EntityCallback, std::less<>>, std::less<>> watches_;
  EntityTable entity_table_;

  std::string server_address_;
  shared::OutgoingGate gate_;

  uint32_t login_count_ = 0;  // bumped per start_login; replies to an older login are dropped
  std::string login_ha_url_;
  std::string login_username_;
  std::string login_flow_id_;
};

}  // namespace home_assistant
