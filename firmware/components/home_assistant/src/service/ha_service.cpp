// Copied from esp32-music-display components/home_assistant/src/service/ha_service.cpp at a4cb6b61; changed: log member; shared::WsClient; no pattern lock, `session` migration, templates, streamed resources, time zone, home location or server time; session writes and log-out fail closed; stubs until task 6a-4: watches, service calls, post_resource, network up, socket callbacks
#include "home_assistant/service/ha_service.h"

#include <utility>

#include "home_assistant/model/ha_url.h"
#include "shared/model/backoff.h"

namespace home_assistant {

namespace {

// The login and the tokens, each under its own key.
constexpr std::string_view kLoginKey = "login";
constexpr std::string_view kTokensKey = "tokens";
constexpr std::string_view kJsonType = "application/json";
constexpr std::string_view kFormType = "application/x-www-form-urlencoded";
constexpr size_t kAuthReplyMaxBytes = 16 * 1024;

bool is_success_status(int status_code) { return status_code >= 200 && status_code < 300; }

std::string_view to_body_text(const HttpResponse& response) {
  return {reinterpret_cast<const char*>(response.body.data()), response.body.size()};
}

HttpRequest make_post_request(std::string url, std::string_view content_type, std::string body) {
  return HttpRequest{HttpMethod::post, std::move(url), std::string{content_type}, {}, std::move(body),
                     kAuthReplyMaxBytes};
}

}  // namespace

HaService::HaService(HttpClient& http, shared::WsClient& ws, HaDiscovery& discovery, shared::KvStore& store,
                     shared::Clock& clock, shared::Scheduler& scheduler)
    : http_(http), ws_(ws), discovery_(discovery), store_(store), clock_(clock), scheduler_(scheduler) {}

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

shared::Result<void> HaService::write_records(const HaSession& session) {
  const auto write_checked = [this](std::string_view key, const std::string& value) {
    return store_.write_string(key, value).and_then([&]() -> shared::Result<void> {
      if (store_.read_string(key).value_or("") != value) return std::unexpected(shared::Error::storage_failed);
      return {};
    });
  };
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

// A failure keeps the session in memory, which is still good; the store then holds it whole or not at all.
void HaService::save_refreshed_session() {
  if (const shared::Result<void> erased = store_.erase_key(kTokensKey); !erased) {
    write_log("ha: session not written: " + std::string(shared::to_error_name(erased.error())));
    return;
  }
  if (!write_records(*session_)) (void)erase_stored_session();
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

shared::Result<void> HaService::erase_session() {
  ++login_count_;  // a reply still on its way must not log in again
  login_flow_id_.clear();
  return drop_session();
}

shared::Result<void> HaService::drop_session() {
  ++session_count_;
  session_.reset();
  saved_login_.reset();  // log out forgets the URL and username too
  const shared::Result<void> erased = erase_stored_session();
  stop_socket();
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

HaStatus HaService::get_status() const { return status_; }

bool HaService::has_session() const { return session_.has_value(); }

std::string HaService::get_username() const {
  if (session_) return session_->username;
  return saved_login_ ? saved_login_->username : std::string{};
}

std::string HaService::get_ha_url() const {
  if (session_) return session_->ha_url;
  return saved_login_ ? saved_login_->ha_url : std::string{};
}

// The connection's watches and actions, Wi-Fi resume and post_resource are not built yet (task 6a-4).
void HaService::set_network_up(bool) {}

void HaService::start_entity_watch(std::string_view, EntityCallback, std::string_view) {}

void HaService::stop_entity_watch(std::string_view, std::string_view) {}

void HaService::send_service_call(const ServiceCall&, DoneCallback on_done) {
  on_done(std::unexpected(shared::Error::network_unreachable));
}

void HaService::fetch_resource(std::string path, size_t max_bytes, BytesCallback on_done) {
  if (!session_) {
    on_done(std::unexpected(shared::Error::auth_rejected));
    return;
  }
  send_fetch_request({HttpMethod::get, make_resource_url(session_->ha_url, path), {}, {}, {}, max_bytes},
                     std::move(on_done));
}

void HaService::post_resource(std::string, std::string, BytesCallback on_done) {
  on_done(std::unexpected(shared::Error::unsupported));
}

void HaService::write_log(std::string_view line) const {
  if (log) log(line);
}

void HaService::set_status(HaStatus status) {
  if (status == status_) {
    return;
  }
  status_ = status;
  if (on_status_changed) {
    on_status_changed(status_);
  }
}

void HaService::set_login_failed(shared::Error error, std::string_view error_code) {
  login_flow_id_.clear();
  write_log("ha: login failed: " + std::string(shared::to_error_name(error)));
  if (on_login_outcome) {
    on_login_outcome({LoginOutcomeKind::failed, make_login_error_text(error, error_code)});
  }
}

void HaService::send_login_step(std::string body, std::string password) {
  std::string url = login_ha_url_ + "/auth/login_flow";
  if (!login_flow_id_.empty()) {
    url += "/" + login_flow_id_;
  }
  http_.send_request(make_post_request(std::move(url), kJsonType, std::move(body)),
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
    const std::string flow_id = login_flow_id_;
    set_login_failed(shared::Error::auth_rejected, step.error_code);
    if (step.kind == LoginStepKind::two_factor) {
      login_flow_id_ = flow_id;  // a wrong code may be tried again on the same flow
    }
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
  http_.send_request(make_post_request(login_ha_url_ + "/auth/token", kFormType, encode_code_exchange(auth_code)),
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
                       ++session_count_;
                       session_ = std::move(*session);
                       fail_refresh_waiters();  // of the session this one replaces
                       if (on_login_outcome) {
                         on_login_outcome({LoginOutcomeKind::logged_in, {}});
                       }
                       attempt_count_ = 0;
                       start_connection();
                     });
}

void HaService::start_connection() {
  if (!session_) {
    set_status(HaStatus::logged_out);
    return;
  }
  if (is_access_token_stale(*session_, clock_.get_unix_s())) {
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
      start_socket();
    } else {
      post_reconnect_job();
    }
  });
}

void HaService::start_socket() {
  ws_.start_socket(make_ws_url(session_->ha_url));
  set_status(HaStatus::connecting);
}

void HaService::stop_socket() { ws_.stop_socket(); }

void HaService::post_reconnect_job() {
  set_status(HaStatus::unreachable);
  scheduler_.post_delayed_job(shared::get_backoff_delay_ms(attempt_count_++),
                              [this, session_count = session_count_, token = ++reconnect_token_] {
                                if (token != reconnect_token_) return;
                                if (session_count == session_count_ && status_ == HaStatus::unreachable) {
                                  start_connection();
                                }
                              });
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
  refresh_waiters_.push_back(std::move(on_done));
  if (refresh_waiters_.size() > 1) {
    return;  // a refresh is already in flight
  }
  http_.send_request(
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
    save_refreshed_session();
    write_log("ha: token refreshed");
  } else {
    refreshed = std::unexpected(next.error());
  }
  for (DoneCallback& waiter : waiters) {
    waiter(refreshed);
  }
}

}  // namespace home_assistant
