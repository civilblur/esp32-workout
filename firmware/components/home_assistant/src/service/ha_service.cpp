// Copied from esp32-music-display components/home_assistant/src/service/ha_service.cpp at a4cb6b61; changed: log member; shared::WsClient; no pattern lock, `session` migration, templates, streamed resources, time zone, home location or server time; session writes and log-out fail closed; post_resource, log_out (revoke), the outgoing gate, the message cap and the quiet window added; a failed login's LoginError, and its URL off the allowlist; cancel_login; a refused refresh backs off on every path; a rejected token is refreshed before the next socket
#include "home_assistant/service/ha_service.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "home_assistant/model/ha_url.h"

namespace home_assistant {

namespace {

// The login and the tokens, each under its own key.
constexpr std::string_view kLoginKey = "login";
constexpr std::string_view kTokensKey = "tokens";
constexpr std::string_view kJsonType = "application/json";
constexpr std::string_view kFormType = "application/x-www-form-urlencoded";
constexpr size_t kAuthReplyMaxBytes = 16 * 1024;
constexpr size_t kTextReplyMaxBytes = 64 * 1024;  // post_resource's reply

bool is_success_status(int status_code) { return status_code >= 200 && status_code < 300; }

std::string_view to_body_text(const HttpResponse& response) {
  return {reinterpret_cast<const char*>(response.body.data()), response.body.size()};
}

HttpRequest make_post_request(std::string url, std::string_view content_type, std::string body) {
  return HttpRequest{HttpMethod::post, std::move(url), std::string{content_type}, {}, std::move(body),
                     kAuthReplyMaxBytes, {}};
}

// Whether the heap has a block of `bytes` right now, asked by allocating one and freeing it at once (O(1) in ESP-IDF's
// TLSF heap; never a heap walk, which stalls the panel), as shared's esp_http_client does before a big body.
bool has_free_block(size_t bytes) {
  void* probe = std::malloc(bytes);
  if (probe == nullptr) return false;
  std::free(probe);
  return true;
}

}  // namespace

HaService::HaService(HttpClient& http, shared::WsClient& ws, HaDiscovery& discovery, shared::KvStore& store,
                     shared::Clock& clock, shared::Scheduler& scheduler)
    : http_(http),
      ws_(ws),
      discovery_(discovery),
      store_(store),
      clock_(clock),
      scheduler_(scheduler),
      gate_([this] { return make_allowlist(); }) {
  gate_.log = [this](std::string_view line) { write_log(line); };
  ws_.on_socket_opened = [this] {
    next_message_id_ = 1;
    subscription_id_ = 0;
  };
  ws_.on_text_received = [this](std::string_view text) { apply_ws_text(text); };
  // A refused upgrade ends a start without on_socket_closed (shared/port/ws_client.h): both back off.
  ws_.on_socket_closed = [this](int32_t) { apply_socket_closed(); };
  ws_.on_upgrade_refused = [this](int32_t) { apply_socket_closed(); };
}

void HaService::fetch_discovered_url(std::function<void(std::optional<std::string>)> on_done) {
  discovery_.fetch_discovered_url(std::move(on_done));
}

void HaService::read_stored_session() {
  if (session_) return;
  const shared::Result<std::string> login = store_.read_string(kLoginKey);
  if (!login) return;
  if (shared::Result<HaLogin> saved_login = parse_login_record(*login)) saved_login_ = std::move(*saved_login);
  const shared::Result<std::string> tokens = store_.read_string(kTokensKey);
  if (!tokens) return;
  if (shared::Result<HaSession> session = parse_session_record(*login, *tokens)) {
    session_ = std::move(*session);
    ++session_count_;
  }
}

shared::Result<void> HaService::write_checked(std::string_view key, const std::string& value) {
  return store_.write_string(key, value).and_then([&]() -> shared::Result<void> {
    if (store_.read_string(key).value_or("") != value) return std::unexpected(shared::Error::storage_failed);
    return {};
  });
}

shared::Result<void> HaService::write_records(const HaSession& session) {
  shared::Result<void> result = write_checked(kLoginKey, encode_login_record(session)).and_then([&] {
    return write_checked(kTokensKey, encode_token_record(session));
  });
  if (result) {
    saved_login_ = HaLogin{session.ha_url, session.username};
  } else {
    write_log("ha: session not written: " + std::string(shared::to_error_name(result.error())));
  }
  return result;
}

shared::Result<void> HaService::erase_stored_session() {
  const shared::Result<void> tokens = store_.erase_key(kTokensKey);
  if (!tokens) (void)store_.write_string(kTokensKey, "");  // empty tokens read back as no session
  const shared::Result<void> login = store_.erase_key(kLoginKey);
  const shared::Result<void> result = tokens ? login : tokens;
  if (!result) write_log("ha: session not erased: " + std::string(shared::to_error_name(result.error())));
  return result;
}

// A failure is only logged: the session in memory is good, and the stored tokens are for the same login.
void HaService::write_refreshed_tokens() {
  if (const shared::Result<void> written = write_checked(kTokensKey, encode_token_record(*session_)); !written) {
    write_log("ha: tokens not written: " + std::string(shared::to_error_name(written.error())));
  }
}

void HaService::start() {
  read_stored_session();
  is_started_ = true;
  std::vector<std::function<void()>> waiting_fetches = std::move(waiting_fetches_);
  waiting_fetches_.clear();
  if (!session_) {
    set_status(HaStatus::logged_out);
  } else {
    start_connection();
  }
  for (const std::function<void()>& send_fetch : waiting_fetches) send_fetch();
}

void HaService::start_login(std::string ha_url_input, std::string username, std::string password) {
  ++login_count_;
  const auto ha_url = make_ha_url(ha_url_input);
  if (!ha_url) {
    login_ha_url_ = std::move(ha_url_input);
    set_login_failed(shared::Error::network_unreachable, {});
    return;
  }
  login_ha_url_ = *ha_url;
  login_username_ = std::move(username);
  login_flow_id_.clear();
  send_login_step(encode_login_start(), std::move(password));
}

void HaService::send_two_factor_code(std::string code) {
  if (login_flow_id_.empty()) {
    set_login_failed(shared::Error::protocol_invalid, {});
    return;
  }
  send_login_step(encode_login_two_factor(code), {});
}

void HaService::cancel_login() {
  ++login_count_;  // a reply still on its way is the cancelled login's
  login_flow_id_.clear();
  login_ha_url_.clear();  // off the outgoing allowlist
}

shared::Result<void> HaService::erase_session() {
  cancel_login();  // a reply still on its way must not log in again
  return drop_session();
}

shared::Result<void> HaService::log_out() {
  if (session_) {
    send_checked_request(make_post_request(session_->ha_url + "/auth/revoke", kFormType,
                                           "token=" + encode_form_value(session_->refresh_token)),
                         [](const shared::Result<HttpResponse>&) {});  // the session is gone when it comes
    write_log("ha: refresh token revoke sent");
  }
  return erase_session();
}

shared::Result<void> HaService::drop_session() {
  ++session_count_;
  session_.reset();
  saved_login_.reset();  // log out forgets the URL and username too
  const shared::Result<void> erased = erase_stored_session();
  stop_socket();
  entity_table_.clear();  // the next session's states are new to every watch
  is_reconnect_waiting_ = false;
  ++reconnect_token_;  // a backoff still waiting was the old session's
  set_status(HaStatus::logged_out);
  fail_refresh_waiters();
  return erased;
}

void HaService::fail_refresh_waiters() {
  std::vector<DoneCallback> waiters = std::move(refresh_waiters_);
  refresh_waiters_.clear();
  for (DoneCallback& waiter : waiters) {
    waiter(std::unexpected(shared::Error::auth_rejected));
  }
}

HaStatus HaService::get_status() const { return reported_status_; }

bool HaService::has_session() const { return session_.has_value(); }

std::string HaService::get_username() const {
  if (session_) return session_->username;
  return saved_login_ ? saved_login_->username : std::string{};
}

std::string HaService::get_ha_url() const {
  if (session_) return session_->ha_url;
  return saved_login_ ? saved_login_->ha_url : std::string{};
}

void HaService::set_network_up(bool is_up) {
  if (is_up == is_network_up_) return;
  is_network_up_ = is_up;
  if (!is_up) return;
  attempt_count_ = 0;  // the failures were the network's: an attempt still in flight backs off from 1 s again too
  if (is_reconnect_waiting_ && session_ && status_ == HaStatus::unreachable) {
    write_log("ha: network back: reconnecting in 1 s");
    post_reconnect_job();
  }
  // After the job (it reports unreachable): the next attempt is a first one again, it says connecting.
  is_retrying_ = false;
  report_status();
}

void HaService::start_entity_watch(std::string_view entity_id, EntityCallback on_change, std::string_view watcher) {
  write_log("ha: entity watch started: " + std::string{entity_id} +
            (watcher.empty() ? "" : " (" + std::string{watcher} + ")"));
  // So the new watch gets the state the next subscription sends.
  if (const auto state = entity_table_.find(entity_id); state != entity_table_.end()) {
    entity_table_.erase(state);
  }
  auto found = watches_.find(entity_id);
  if (found == watches_.end()) {
    found = watches_.try_emplace(std::pmr::string{entity_id}).first;
  }
  if (const auto watch = found->second.find(watcher); watch != found->second.end()) {
    watch->second = std::move(on_change);
  } else {
    found->second.emplace(watcher, std::move(on_change));
  }
  send_entity_subscription();
}

void HaService::stop_entity_watch(std::string_view entity_id, std::string_view watcher) {
  const auto found = watches_.find(entity_id);
  if (found == watches_.end()) {
    return;
  }
  if (const auto watch = found->second.find(watcher); watch != found->second.end()) {
    found->second.erase(watch);
  }
  if (!found->second.empty()) {
    return;  // other watchers keep the entity subscribed
  }
  watches_.erase(found);
  if (const auto state = entity_table_.find(entity_id); state != entity_table_.end()) {
    entity_table_.erase(state);
  }
  send_entity_subscription();
}

void HaService::send_service_call(const ServiceCall& call, DoneCallback on_done) {
  if (status_ != HaStatus::connected) {
    on_done(std::unexpected(shared::Error::network_unreachable));
    return;
  }
  const int32_t id = make_message_id();
  pending_calls_.insert_or_assign(id, std::move(on_done));
  ws_.send_text(encode_service_call(id, call));
}

void HaService::fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) {
  if (!session_) {
    on_done(std::unexpected(shared::Error::auth_rejected));
    return;
  }
  send_fetch_request({HttpMethod::get, make_resource_url(session_->ha_url, path), {}, {}, {}, max_bytes, {}},
                     std::move(on_done));
}

void HaService::post_resource(std::string path, std::string json_body, BytesCallback on_done, std::string log_path) {
  if (!session_) {
    on_done(std::unexpected(shared::Error::auth_rejected));
    return;
  }
  send_fetch_request({HttpMethod::post, make_resource_url(session_->ha_url, path), std::string{kJsonType}, {},
                      std::move(json_body), kTextReplyMaxBytes, std::move(log_path)},
                     std::move(on_done));
}

void HaService::write_log(std::string_view line) const {
  if (log) log(line);
}

void HaService::set_status(HaStatus status) {
  status_ = status;
  if (status == HaStatus::unreachable) is_retrying_ = true;
  if (status == HaStatus::connected || status == HaStatus::logged_out) is_retrying_ = false;
  report_status();
}

void HaService::report_status() {
  const HaStatus reported =
      status_ == HaStatus::connecting && is_retrying_ ? HaStatus::unreachable : status_;
  if (reported == reported_status_) {
    return;
  }
  reported_status_ = reported;
  if (on_status_changed) {
    on_status_changed(reported_status_);
  }
}

void HaService::set_login_failed(shared::Error error, std::string_view error_code, bool is_code_retry) {
  if (!is_code_retry) {
    login_flow_id_.clear();
    login_ha_url_.clear();  // off the outgoing allowlist; LOG IN starts a new login
  }
  write_log("ha: login failed: " + std::string(shared::to_error_name(error)));
  if (on_login_outcome) {
    on_login_outcome({LoginOutcomeKind::failed, make_login_error(error, error_code)});
  }
}

void HaService::send_login_step(std::string body, std::string password) {
  std::string url = login_ha_url_ + "/auth/login_flow";
  if (!login_flow_id_.empty()) {
    url += "/" + login_flow_id_;
  }
  send_checked_request(make_post_request(std::move(url), kJsonType, std::move(body)),
                       [this, login_count = login_count_, password = std::move(password)](
                           shared::Result<HttpResponse> reply) mutable {
                       if (login_count != login_count_) {
                         return;
                       }
                       if (!reply) {
                         set_login_failed(reply.error(), {});
                         return;
                       }
                       // Login flow errors come back as 200 with `errors`; other statuses are refusals.
                       if (!is_success_status(reply->status_code)) {
                         set_login_failed(shared::Error::remote_rejected, {});
                         return;
                       }
                       const auto step = parse_login_step(to_body_text(*reply));
                       if (!step) {
                         set_login_failed(step.error(), {});
                         return;
                       }
                       apply_login_step(*step, std::move(password));
                     });
}

void HaService::apply_login_step(const LoginStep& step, std::string password) {
  if (!step.flow_id.empty()) {
    login_flow_id_ = step.flow_id;
  }
  if (step.kind == LoginStepKind::code_ready) {
    send_code_exchange(step.auth_code);
    return;
  }
  if (step.kind == LoginStepKind::aborted || !step.error_code.empty()) {
    // A wrong code may be tried again on the same flow, at the same URL.
    set_login_failed(shared::Error::auth_rejected, step.error_code, step.kind == LoginStepKind::two_factor);
    return;
  }
  if (step.kind == LoginStepKind::two_factor) {
    if (on_login_outcome) {
      on_login_outcome({LoginOutcomeKind::needs_two_factor, {}});
    }
    return;
  }
  if (password.empty()) {
    set_login_failed(shared::Error::protocol_invalid, {});  // the credentials form again, without an error
    return;
  }
  send_login_step(encode_login_credentials(login_username_, password), {});
}

void HaService::send_code_exchange(std::string auth_code) {
  send_checked_request(make_post_request(login_ha_url_ + "/auth/token", kFormType, encode_code_exchange(auth_code)),
                       [this, login_count = login_count_](shared::Result<HttpResponse> reply) {
                       if (login_count != login_count_) {
                         return;
                       }
                       if (!reply) {
                         set_login_failed(reply.error(), {});
                         return;
                       }
                       if (!is_success_status(reply->status_code)) {
                         set_login_failed(shared::Error::remote_rejected, {});
                         return;
                       }
                       auto session = parse_token_response(to_body_text(*reply), login_ha_url_, login_username_,
                                                           clock_.get_unix_s());
                       if (!session) {
                         set_login_failed(session.error(), {});
                         return;
                       }
                       login_flow_id_.clear();
                       // Old tokens that stay must stay with their own login: nothing else is written.
                       if (const shared::Result<void> erased = store_.erase_key(kTokensKey); !erased) {
                         set_login_failed(erased.error(), {});
                         return;
                       }
                       if (const shared::Result<void> written = write_records(*session); !written) {
                         (void)drop_session();
                         set_login_failed(written.error(), {});
                         return;
                       }
                       write_log("ha: logged in");
                       stop_socket();
                       is_reconnect_waiting_ = false;
                       ++reconnect_token_;  // a backoff still waiting was the old session's
                       ++session_count_;
                       session_ = std::move(*session);
                       fail_refresh_waiters();  // of the session this one replaces
                       if (on_login_outcome) {
                         on_login_outcome({LoginOutcomeKind::logged_in, {}});
                       }
                       attempt_count_ = 0;
                       is_retrying_ = false;  // a new login's first attempt says connecting
                       start_connection();
                     });
}

void HaService::start_connection() {
  if (!session_) {
    set_status(HaStatus::logged_out);
    return;
  }
  if (is_access_token_stale(*session_, clock_.get_unix_s())) {
    set_status(HaStatus::connecting);  // also during a boot refresh: the session is there
    start_refreshed_connection();
  } else {
    start_socket();
  }
}

void HaService::start_refreshed_connection() {
  start_token_refresh([this, session_count = session_count_](shared::Result<void> refreshed) {
    if (session_count != session_count_ || !session_) {
      return;  // logged out (revoked) or replaced meanwhile
    }
    if (refreshed) {
      is_auth_refreshed_ = true;  // the socket's token is fresh: if Home Assistant rejects it, the next backs off
      start_socket();
    } else {
      is_auth_refreshed_ = false;  // not refreshed; the token stays stale, so the next start refreshes first
      set_status(HaStatus::unreachable);  // the refusal's backoff job (apply_refresh_reply) reconnects
    }
  });
}

// The socket goes only to the session's own URL, always on the outgoing allowlist.
void HaService::start_socket() {
  is_socket_started_ = true;
  ws_.start_socket(make_ws_url(session_->ha_url));
  set_status(HaStatus::connecting);
}

void HaService::stop_socket() {
  is_socket_started_ = false;
  subscription_id_ = 0;
  ws_.stop_socket();
  std::map<int32_t, DoneCallback> calls = std::move(pending_calls_);
  pending_calls_.clear();
  for (auto& [id, on_done] : calls) {
    on_done(std::unexpected(shared::Error::network_unreachable));
  }
}

void HaService::post_reconnect_job() {
  set_status(HaStatus::unreachable);
  post_backoff_job();
}

void HaService::post_backoff_job() {
  is_reconnect_waiting_ = true;
  scheduler_.post_delayed_job(take_backoff_delay_ms(), [this, session_count = session_count_,
                                                        token = ++reconnect_token_] {
    if (token != reconnect_token_) return;
    is_reconnect_waiting_ = false;
    if (session_count == session_count_ && status_ == HaStatus::unreachable) {
      start_connection();
    }
  });
}

uint32_t HaService::take_backoff_delay_ms() {
  const uint32_t delay_ms = kReconnectDelaysMs[std::min<size_t>(attempt_count_, kReconnectDelaysMs.size() - 1)];
  if (attempt_count_ < kReconnectDelaysMs.size()) ++attempt_count_;
  return delay_ms;
}

void HaService::apply_ws_text(std::string_view text) {
  if (text.size() > shared::kWsMessageMaxBytes) {
    write_log("home assistant: message too large");
    return;
  }
  if (!has_free_block(text.size() + kMessageSpareBytes)) {  // room to parse it
    write_log("ha: message dropped: low memory");
    return;
  }
  const auto message = parse_ws_message(text);
  if (!message || !session_) {
    write_log(std::string{"ha: socket message dropped: "} + (message ? "no session" : "unreadable") + ", " +
              std::to_string(text.size()) + " bytes");
    return;
  }
  switch (message->kind) {
    case WsKind::auth_required:
      ws_.send_text(encode_auth(session_->access_token));
      break;
    case WsKind::auth_ok:
      write_log("ha: socket auth ok");
      attempt_count_ = 0;
      is_auth_refreshed_ = false;
      quiet_until_ms_ = clock_.get_uptime_ms() + kHaQuietMs;
      set_status(HaStatus::connected);
      send_entity_subscription();
      break;
    case WsKind::auth_invalid:
      stop_socket();
      // A rejected token is never presented again (each one counts as a failed login, and Home Assistant's IP ban
      // locks the device out): stale in memory, so the next start refreshes before any socket.
      session_->expires_at_s = 0;
      if (is_auth_refreshed_) {
        // Rejected right after a refresh: refreshing once more at once won't help; refresh after the backoff.
        write_log("ha: socket auth invalid again; refreshing after the backoff");
        post_reconnect_job();
        break;
      }
      write_log("ha: socket auth invalid; refreshing the token");
      start_refreshed_connection();
      break;
    case WsKind::result:
      if (const auto found = pending_calls_.find(message->id); found != pending_calls_.end()) {
        DoneCallback on_done = std::move(found->second);
        pending_calls_.erase(found);
        on_done(message->is_success ? shared::Result<void>{} : std::unexpected(shared::Error::remote_rejected));
      }
      break;
    case WsKind::event:
      if (subscription_id_ != 0 && message->id == subscription_id_ && message->event != nullptr) {
        apply_entities_message(*message->event);
      }
      break;
    case WsKind::pong:
    case WsKind::other:
      break;
  }
}

void HaService::apply_socket_closed() {
  if (!is_socket_started_) {
    return;  // closed by this service
  }
  write_log("ha: socket closed");
  stop_socket();
  if (session_) {
    post_reconnect_job();
  }
}

// The table is changed in place; it names the entities whose state or attributes really changed (not, e.g., only a
// timestamp, which the table doesn't keep). Each changed watched entity is copied once, with its callbacks: the
// callbacks run after the table is updated and may start or stop a watch, which drops the entity from the table.
void HaService::apply_entities_message(const cJSON& event) {
  const shared::Result<std::vector<std::string_view>> changed_ids = apply_entities_event(entity_table_, event);
  if (!changed_ids) {
    return;
  }
  const bool is_resent = clock_.get_uptime_ms() < quiet_until_ms_;
  struct Change {
    EntityState state;
    std::vector<EntityCallback> callbacks;
  };
  std::vector<Change> changes;
  for (const std::string_view entity_id : *changed_ids) {
    const auto next = entity_table_.find(entity_id);
    const auto watch = watches_.find(entity_id);
    if (next == entity_table_.end() || watch == watches_.end()) {
      continue;
    }
    Change& change = changes.emplace_back(Change{.state = next->second, .callbacks = {}});
    change.state.is_resent = is_resent;
    for (const auto& [watcher, on_change] : watch->second) {
      change.callbacks.push_back(on_change);
    }
  }
  for (const Change& change : changes) {
    for (const EntityCallback& on_change : change.callbacks) {
      on_change(change.state);
    }
  }
}

void HaService::send_entity_subscription() {
  if (status_ != HaStatus::connected) {
    return;  // auth_ok subscribes
  }
  if (subscription_id_ != 0) {
    ws_.send_text(encode_unsubscribe(make_message_id(), subscription_id_));
    subscription_id_ = 0;
  }
  if (watches_.empty()) {
    return;
  }
  std::vector<std::string_view> entity_ids;
  for (const auto& [entity_id, watchers] : watches_) {
    entity_ids.push_back(entity_id);
  }
  subscription_id_ = make_message_id();
  ws_.send_text(encode_subscribe_entities(subscription_id_, entity_ids));
}

int32_t HaService::make_message_id() { return next_message_id_++; }

shared::OutgoingAllowlist HaService::make_allowlist() const {
  const std::array<std::string, 3> addresses = {session_ ? session_->ha_url : std::string{}, login_ha_url_,
                                                server_address_};
  return shared::make_outgoing_allowlist(addresses);
}

void HaService::send_checked_request(HttpRequest request,
                                     std::function<void(shared::Result<HttpResponse>)> on_done) {
  if (!gate_.is_outgoing_allowed(request.url)) {
    on_done(std::unexpected(shared::Error::outgoing_refused));
    return;
  }
  http_.send_request(std::move(request), std::move(on_done));
}

void HaService::send_authorized_request(HttpRequest request, bool can_refresh,
                                        std::function<void(shared::Result<HttpResponse>)> on_done) {
  if (!is_started_) {  // before Wi-Fi: the request could only fail
    waiting_fetches_.push_back([this, request = std::move(request), can_refresh, on_done = std::move(on_done)] {
      send_authorized_request(request, can_refresh, on_done);
    });
    return;
  }
  if (!session_) {
    on_done(std::unexpected(shared::Error::auth_rejected));
    return;
  }
  if (!gate_.is_outgoing_allowed(request.url)) {  // before any refresh: nothing is sent for it
    on_done(std::unexpected(shared::Error::outgoing_refused));
    return;
  }
  auto send_after_refresh = [this, request, on_done]() mutable {
    start_token_refresh(
        [this, request = std::move(request), on_done = std::move(on_done)](shared::Result<void> refreshed) mutable {
          if (!refreshed) {
            on_done(std::unexpected(refreshed.error()));
            return;
          }
          send_authorized_request(std::move(request), false, std::move(on_done));
        });
  };
  if (can_refresh && is_access_token_stale(*session_, clock_.get_unix_s())) {
    send_after_refresh();
    return;
  }
  // Only Home Assistant gets the token.
  const bool is_on_ha = request.url.starts_with(session_->ha_url + "/");
  request.bearer_token = is_on_ha ? session_->access_token : std::string{};
  http_.send_request(std::move(request), [can_refresh, is_on_ha, send_after_refresh = std::move(send_after_refresh),
                                          on_done](shared::Result<HttpResponse> reply) mutable {
    if (reply && reply->status_code == 401 && can_refresh && is_on_ha) {
      send_after_refresh();
      return;
    }
    on_done(std::move(reply));
  });
}

void HaService::send_fetch_request(HttpRequest request, BytesCallback on_done) {
  send_authorized_request(std::move(request), true,
                          [on_done = std::move(on_done)](shared::Result<HttpResponse> reply) {
                            if (!reply) {
                              on_done(std::unexpected(reply.error()));
                            } else if (reply->status_code == 401 || reply->status_code == 403) {
                              // With a fresh token (a 401 was refreshed once already): this user may not.
                              on_done(std::unexpected(shared::Error::forbidden));
                            } else if (!is_success_status(reply->status_code)) {
                              on_done(std::unexpected(shared::Error::remote_rejected));
                            } else {
                              on_done(std::move(reply->body));
                            }
                          });
}

void HaService::start_token_refresh(DoneCallback on_done) {
  if (!session_) {  // logged out meanwhile (a revoked refresh token): nothing to refresh with
    on_done(std::unexpected(shared::Error::auth_rejected));
    return;
  }
  if (refresh_waiters_.empty() && is_reconnect_waiting_) {
    // Backing off (a refused refresh, or the connection): never refreshed again at once (Home Assistant's IP ban).
    on_done(std::unexpected(shared::Error::network_unreachable));
    return;
  }
  refresh_waiters_.push_back(std::move(on_done));
  if (refresh_waiters_.size() > 1) {
    return;  // a refresh is already in flight
  }
  send_checked_request(
      make_post_request(session_->ha_url + "/auth/token", kFormType, encode_token_refresh(session_->refresh_token)),
      [this, session_count = session_count_](shared::Result<HttpResponse> reply) {
        apply_refresh_reply(session_count, std::move(reply));
      });
}

void HaService::apply_refresh_reply(uint32_t session_count, shared::Result<HttpResponse> reply) {
  if (session_count != session_count_ || !session_) {
    return;  // that session's waiters were failed when it went; the ones waiting now are another's
  }
  std::vector<DoneCallback> waiters = std::move(refresh_waiters_);
  refresh_waiters_.clear();
  shared::Result<void> refreshed;
  if (!reply) {
    refreshed = std::unexpected(reply.error());
  } else if (is_session_revoked(reply->status_code, to_body_text(*reply))) {
    write_log("ha: session revoked, logged out");
    (void)drop_session();
    refreshed = std::unexpected(shared::Error::auth_rejected);
  } else if (!is_success_status(reply->status_code)) {
    write_log("ha: token refresh refused: HTTP " + std::to_string(reply->status_code));
    refreshed = std::unexpected(shared::Error::remote_rejected);
  } else if (auto next = apply_refresh_response(*session_, to_body_text(*reply), clock_.get_unix_s())) {
    session_ = std::move(*next);
    write_refreshed_tokens();
    write_log("ha: token refreshed");
    // The backoff of earlier refusals is over; a token Home Assistant keeps rejecting keeps backing off longer.
    if (!is_auth_refreshed_) attempt_count_ = 0;
  } else {
    refreshed = std::unexpected(next.error());
  }
  // Any refusal but a revocation keeps the session and backs off: the next refresh waits for the backoff job.
  if (!refreshed && session_) post_backoff_job();
  for (DoneCallback& waiter : waiters) {
    waiter(refreshed);
  }
}

}  // namespace home_assistant
