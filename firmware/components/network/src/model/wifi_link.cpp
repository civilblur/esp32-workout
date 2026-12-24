#include "network/model/wifi_link.h"

namespace network {
namespace {

WifiStatus to_retry_status(uint32_t attempt_count) {
  return attempt_count >= kWifiAttemptLimit ? WifiStatus::unreachable : WifiStatus::joining;
}

}  // namespace

WifiLink apply_wifi_event(WifiLink link, const WifiEvent& event) {
  if (const auto* started = std::get_if<WifiJoinStarted>(&event)) {
    return WifiLink{to_retry_status(started->attempt_count), started->ssid, started->attempt_count, false};
  }
  if (std::holds_alternative<WifiLeft>(event)) {
    return WifiLink{};
  }
  if (std::holds_alternative<WifiTurnedOff>(event)) {
    return WifiLink{.status = WifiStatus::off};
  }
  if (link.status == WifiStatus::off) {
    return link;  // a late answer from the radio
  }
  if (const auto* round_failed = std::get_if<WifiRoundFailed>(&event)) {
    link.attempt_count = round_failed->failed_round_count;
    link.status = to_retry_status(link.attempt_count);
    return link;
  }
  if (link.status == WifiStatus::wrong_password) {
    return link;
  }
  if (std::holds_alternative<WifiConnected>(event)) {
    link.status = WifiStatus::connected;
    link.attempt_count = 0;
    link.has_connected = true;
    return link;
  }
  const auto& disconnected = std::get<WifiDisconnected>(event);
  if (disconnected.reason == DisconnectReason::auth_failed && can_retry_join(link) && !link.has_connected) {
    link.status = WifiStatus::wrong_password;
    return link;
  }
  ++link.attempt_count;
  link.status = to_retry_status(link.attempt_count);
  return link;
}

bool can_retry_join(const WifiLink& link) {
  return link.status == WifiStatus::joining || link.status == WifiStatus::unreachable;
}

bool is_join_failed(const WifiLink& link) { return link.status == WifiStatus::unreachable; }

}  // namespace network
