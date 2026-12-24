#include "network/service/network_service.h"

#include <utility>

#include "shared/model/backoff.h"

namespace network {
namespace {

uint32_t get_retry_delay_ms(uint32_t attempt_count) {
  return shared::get_backoff_delay_ms(attempt_count == 0 ? 0 : attempt_count - 1);
}

}  // namespace

NetworkService::NetworkService(WifiRadio& radio, shared::KvStore& network_store, shared::Scheduler& scheduler)
    : radio_(radio), store_(network_store), scheduler_(scheduler) {
  radio_.on_scan_done = [this](std::vector<AccessPoint> scanned) { apply_scan(std::move(scanned)); };
  radio_.on_wifi_event = [this](const WifiEvent& event) { apply_event(event); };
}

void NetworkService::start() {
  auto saved = store_.read_networks();
  saved_networks_ = saved ? std::move(*saved) : SavedNetworks{};
  if (saved_networks_.empty()) return;
  // The newest saved network shows as joining while the first scan runs.
  apply_event(WifiJoinStarted{saved_networks_.front().ssid});
  start_auto_join(0);
}

void NetworkService::start_scan() {
  if (is_scan_pending_) return;
  is_scan_pending_ = true;
  radio_.start_scan();
}

void NetworkService::start_join(WifiCredentials credentials) {
  // A join may be on its way (an auto-join of a saved network, or this join's retry): leave it first, so its late
  // answer (an auth failure, say) is dropped by the radio and never counts as the end of the join the user started.
  if (can_retry_join(link_)) radio_.stop_join();
  ++join_generation_;
  is_auto_join_ = false;
  is_manual_join_ = true;
  is_round_scan_pending_ = false;
  join_queue_.clear();
  credentials_ = std::move(credentials);
  apply_event(WifiJoinStarted{credentials_.ssid});
  radio_.start_join(credentials_);
}

void NetworkService::start_saved_join(std::string_view ssid) {
  if (const WifiCredentials* network = get_saved_network(saved_networks_, ssid)) start_join(*network);
}

shared::Result<void> NetworkService::erase_saved_network(std::string_view ssid) {
  saved_networks_ = apply_network_forgotten(std::move(saved_networks_), ssid);
  shared::Result<void> result = store_.write_networks(saved_networks_);
  const bool is_on_it = link_.status == WifiStatus::connected || can_retry_join(link_);
  if (credentials_.ssid == ssid && is_on_it) stop_forgotten_join();
  return result;
}

// The device leaves the forgotten network (no failed join: the radio reports nothing for it), then auto-joins as
// after a drop; with no saved network left, the link is back to no_credentials.
void NetworkService::stop_forgotten_join() {
  ++join_generation_;  // a pending retry or round of it is dropped
  is_auto_join_ = false;
  is_manual_join_ = false;
  is_round_scan_pending_ = false;
  join_queue_.clear();
  radio_.stop_join();
  if (saved_networks_.empty()) {
    apply_event(WifiLeft{});
    return;
  }
  apply_event(WifiJoinStarted{saved_networks_.front().ssid, 1});  // joining, as after a drop
  start_auto_join(1);
}

const WifiLink& NetworkService::get_link() const { return link_; }

bool NetworkService::has_credentials() const { return !saved_networks_.empty(); }

std::string NetworkService::get_current_ssid() const {
  return link_.status == WifiStatus::connected ? link_.ssid : std::string{};
}

std::vector<std::string> NetworkService::get_saved_ssids() const {
  std::vector<std::string> ssids;
  for (const WifiCredentials& network : saved_networks_) ssids.push_back(network.ssid);
  return ssids;
}

void NetworkService::apply_scan(std::vector<AccessPoint> scanned) {
  is_scan_pending_ = false;
  const bool is_round = is_round_scan_pending_ && is_auto_join_;
  is_round_scan_pending_ = false;
  if (is_round) join_queue_ = make_join_order(saved_networks_, scanned, {});
  if (on_scan_done) on_scan_done(make_network_list(std::move(scanned)));
  if (is_round) start_next_auto_join();
}

void NetworkService::apply_event(const WifiEvent& event) {
  const bool was_connected = link_.status == WifiStatus::connected;
  link_ = apply_wifi_event(std::move(link_), event);
  const bool is_joined = std::holds_alternative<WifiConnected>(event) && link_.status == WifiStatus::connected;
  if (is_joined) {
    is_auto_join_ = false;
    join_queue_.clear();
    failed_round_count_ = 0;
    // Saved only now. A store that cannot be written keeps the list for this run.
    saved_networks_ = apply_network_joined(std::move(saved_networks_), credentials_);
    (void)store_.write_networks(saved_networks_);
  }
  if (on_link_changed) on_link_changed(link_);
  if (is_joined && is_manual_join_) {
    is_manual_join_ = false;
    if (on_join_done) on_join_done(JoinResult::connected);
  }
  if (std::holds_alternative<WifiDisconnected>(event)) apply_failed_join(was_connected);
}

void NetworkService::apply_failed_join(bool was_connected) {
  // A drop: auto-join rounds, the first after the backoff.
  if (was_connected && has_credentials()) {
    start_auto_join(link_.attempt_count);
    return;
  }
  if (is_auto_join_) {
    start_next_auto_join();
    return;
  }
  if (!is_manual_join_) return;
  if (link_.status == WifiStatus::wrong_password) {
    finish_manual_join(JoinResult::wrong_password);
  } else if (link_.status == WifiStatus::unreachable) {
    finish_manual_join(JoinResult::failed);
  } else if (can_retry_join(link_)) {
    post_join_job(get_retry_delay_ms(link_.attempt_count), [this] {
      if (can_retry_join(link_)) radio_.start_join(credentials_);
    });
  }
}

// A manual join that did not connect: auto-join goes back to the saved networks (the old one, after a change of
// network), then the answer; the answer's handler may start a join of its own.
void NetworkService::finish_manual_join(JoinResult result) {
  is_manual_join_ = false;
  ++join_generation_;
  if (has_credentials()) start_auto_join(1);
  if (on_join_done) on_join_done(result);
}

void NetworkService::start_auto_join(uint32_t failed_round_count) {
  ++join_generation_;
  is_auto_join_ = true;
  failed_round_count_ = failed_round_count;
  join_queue_.clear();
  if (failed_round_count == 0) {
    start_auto_round();
    return;
  }
  post_join_job(get_retry_delay_ms(failed_round_count), [this] { start_auto_round(); });
}

void NetworkService::start_auto_round() {
  is_round_scan_pending_ = true;
  start_scan();
}

void NetworkService::start_next_auto_join() {
  if (!join_queue_.empty()) {
    credentials_ = std::move(join_queue_.front());
    join_queue_.erase(join_queue_.begin());
    apply_event(WifiJoinStarted{credentials_.ssid, failed_round_count_});
    radio_.start_join(credentials_);
    return;
  }
  ++failed_round_count_;
  apply_event(WifiRoundFailed{failed_round_count_});
  post_join_job(get_retry_delay_ms(failed_round_count_), [this] { start_auto_round(); });
}

void NetworkService::post_join_job(uint32_t delay_ms, std::function<void()> job) {
  scheduler_.post_delayed_job(delay_ms, [this, generation = join_generation_, job = std::move(job)] {
    if (generation == join_generation_) job();
  });
}

}  // namespace network
