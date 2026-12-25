// Copied from esp32-music-display components/home_assistant/include/home_assistant/service/ha_service.h at a4cb6b61; changed: shared::WsClient; log member; no pattern lock, `session` migration, templates, streamed resources, time zone, home location or server time
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/ha_session.h"
#include "home_assistant/model/login_flow.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/port/ha_discovery.h"
#include "home_assistant/port/http_client.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "shared/port/ws_client.h"

namespace home_assistant {

enum class LoginOutcomeKind { needs_two_factor, logged_in, failed };

struct LoginOutcome {
  LoginOutcomeKind kind;
  std::string error_text;  // set when failed, from make_login_error_text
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
  // Wi-Fi up (true) or down (false). Does nothing yet (task 6a-4).
  void set_network_up(bool is_up);
  void start_login(std::string ha_url_input, std::string username, std::string password);
  void send_two_factor_code(std::string code);
  // The user's log out: cancels a login in progress, erases the login and the tokens, stops the socket, logged_out.
  // An error means the store may still hold them (the tokens emptied if it could); the session is gone either way.
  shared::Result<void> erase_session();
  bool has_session() const;
  // The session's, else the saved login's (no tokens: the login form opens filled in).
  std::string get_username() const;
  std::string get_ha_url() const;
  // The URL of the last login started (start_login, as made by make_ha_url): the owner's while it logs in (the
  // outgoing allowlist). Empty before any.
  const std::string& get_login_ha_url() const { return login_ha_url_; }
  std::function<void(const LoginOutcome&)> on_login_outcome;
  std::function<void(std::string_view)> log;  // never given a password, token or reply body

  void start_entity_watch(std::string_view entity_id, EntityCallback on_change, std::string_view watcher = {}) override;
  void stop_entity_watch(std::string_view entity_id, std::string_view watcher = {}) override;
  void send_service_call(const ServiceCall& call, DoneCallback on_done) override;
  void fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) override;
  void post_resource(std::string path, std::string json_body, BytesCallback on_done) override;
  HaStatus get_status() const override;

 private:
  void write_log(std::string_view line) const;
  void set_status(HaStatus status);
  void set_login_failed(shared::Error error, std::string_view error_code);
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
  void stop_socket();
  void post_reconnect_job();           // unreachable; retry after backoff (replaces a retry still waiting)
  void start_token_refresh(DoneCallback on_done);
  void apply_refresh_reply(uint32_t session_count, shared::Result<HttpResponse> reply);
  // Adds the bearer token (only for URLs on Home Assistant), refreshes a stale token first, and after a 401
  // refreshes and retries once. Before start(), waits for it.
  void send_authorized_request(HttpRequest request, bool can_refresh,
                               std::function<void(shared::Result<HttpResponse>)> on_done);
  void send_fetch_request(HttpRequest request, BytesCallback on_done);  // non-2xx → remote_rejected

  HttpClient& http_;
  shared::WsClient& ws_;
  HaDiscovery& discovery_;
  shared::KvStore& store_;
  shared::Clock& clock_;
  shared::Scheduler& scheduler_;

  HaStatus status_ = HaStatus::logged_out;
  std::optional<HaSession> session_;
  std::optional<HaLogin> saved_login_;  // the stored login, also without tokens
  uint32_t session_count_ = 0;  // bumped when the session is replaced or erased; stale replies are dropped
  uint32_t attempt_count_ = 0;  // connection attempts since the last success, for backoff
  uint32_t reconnect_token_ = 0;  // counted up by each reconnect posted: only the latest one runs
  std::vector<DoneCallback> refresh_waiters_;  // callers waiting for the token refresh in flight
  bool is_started_ = false;                     // start() ran (Wi-Fi is up); REST fetches wait for it
  std::vector<std::function<void()>> waiting_fetches_;  // REST fetches asked for before start(), sent by it

  uint32_t login_count_ = 0;  // bumped per start_login; replies to an older login are dropped
  std::string login_ha_url_;
  std::string login_username_;
  std::string login_flow_id_;
};

}  // namespace home_assistant
