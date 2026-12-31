// The changes channel: see sync/service/changes_channel.h.
#include "sync/service/changes_channel.h"

#include <algorithm>
#include <string>
#include <utility>

namespace server_sync {
namespace {

constexpr int32_t kUnauthorized = 401;

}  // namespace

ChangesChannel::ChangesChannel(shared::WsClient& ws, SyncService& sync, shared::Scheduler& scheduler,
                               std::function<std::optional<ChannelTarget>()> get_target)
    : ws_(ws), sync_(sync), scheduler_(scheduler), get_target_(std::move(get_target)) {
  ws_.on_socket_opened = [this] { apply_opened(); };
  ws_.on_text_received = [this](std::string_view text) { apply_text(text); };
  ws_.on_socket_closed = [this](int32_t close_code) {
    write_log("changes channel: closed " + std::to_string(close_code));
    apply_finished(close_code == kChannelRevokedCloseCode);
  };
  ws_.on_upgrade_refused = [this](int32_t http_status) {
    write_log("changes channel: refused " + std::to_string(http_status));
    apply_finished(http_status == kUnauthorized);
  };
}

ChangesChannel::~ChangesChannel() {
  ws_.on_socket_opened = {};
  ws_.on_text_received = {};
  ws_.on_socket_closed = {};
  ws_.on_upgrade_refused = {};
}

void ChangesChannel::start() {
  if (is_started_) return;
  is_started_ = true;
  if (is_link_up_) schedule_first_connect();
}

void ChangesChannel::stop() {
  close_socket();
  is_started_ = false;
  is_link_up_ = false;
  is_token_refused_ = false;
  attempt_count_ = 0;
}

void ChangesChannel::set_link_up(bool is_up) {
  if (is_up == is_link_up_) return;
  is_link_up_ = is_up;
  attempt_count_ = 0;
  if (!is_up) {
    close_socket();
  } else if (is_started_ && !is_token_refused_) {
    schedule_first_connect();
  }
}

void ChangesChannel::on_paired() {
  close_socket();
  is_token_refused_ = false;
  attempt_count_ = 0;
  connect();
}

void ChangesChannel::on_unpaired() { close_socket(); }

void ChangesChannel::connect() {
  if (!is_started_ || !is_link_up_ || is_token_refused_ || is_socket_started_) return;
  std::optional<ChannelTarget> target = get_target_();
  if (!target) return;
  is_socket_started_ = true;
  ++socket_number_;
  ws_.start_socket(std::move(target->url) + "?live=1", std::move(target->token));
}

void ChangesChannel::close_socket() {
  ++schedule_number_;
  if (!is_socket_started_) return;
  is_socket_started_ = false;
  ++socket_number_;
  ws_.stop_socket();
  // A teardown here (link down, unpaired, a new token or address, stop) ends the stream as a drop does.
  if (on_open_changed) on_open_changed(false);
}

// The try after link up is not a reconnect: the first drop still waits the first delay.
void ChangesChannel::schedule_first_connect() {
  schedule_connect();
  attempt_count_ = 0;
}

void ChangesChannel::schedule_connect() {
  const uint32_t delay_ms =
      kChannelReconnectDelaysMs[std::min(attempt_count_, kChannelReconnectDelaysMs.size() - 1)];
  if (attempt_count_ < kChannelReconnectDelaysMs.size()) ++attempt_count_;
  scheduler_.post_delayed_job(delay_ms, [this, alive = std::weak_ptr<bool>(alive_), number = ++schedule_number_] {
    if (!alive.expired() && number == schedule_number_) connect();
  });
}

// Only a connection that stays starts the backoff over: one that drops at once keeps backing off. One that stays also
// shows the server is back, so the sync need not wait out its own.
void ChangesChannel::apply_opened() {
  write_log("changes channel: open");
  if (on_open_changed) on_open_changed(true);
  scheduler_.post_delayed_job(kChannelStableOpenMs,
                              [this, alive = std::weak_ptr<bool>(alive_), number = socket_number_] {
                                if (alive.expired() || number != socket_number_) return;
                                attempt_count_ = 0;
                                sync_.end_offline_backoff();
                              });
}

void ChangesChannel::apply_text(std::string_view text) {
  if (!get_target_()) return;  // no longer paired: whatever still arrives is nobody's
  if (const std::optional<ChangesMessage> message = parse_changes_message(text)) {
    sync_.note_server_changes(message->change_no);
    return;
  }
  if (std::optional<session::LiveState> live = parse_live_message(text)) {
    if (on_live) on_live(std::move(*live));
    return;
  }
  write_log("changes channel: bad message");
}

void ChangesChannel::apply_finished(bool is_token_refused) {
  is_socket_started_ = false;
  if (on_open_changed) on_open_changed(false);
  ++socket_number_;
  if (is_token_refused) {
    is_token_refused_ = true;
    ++schedule_number_;
    sync_.check_server_now();
  } else if (is_link_up_) {
    schedule_connect();
  }
}

void ChangesChannel::write_log(std::string_view line) const {
  if (log) log(line);
}

}  // namespace server_sync
