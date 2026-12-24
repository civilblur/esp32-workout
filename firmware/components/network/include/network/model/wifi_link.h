#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace network {

// off: Wi-Fi turned off on the Wi-Fi list (the radio stopped).
enum class WifiStatus { no_credentials, joining, connected, wrong_password, unreachable, off };
enum class DisconnectReason { auth_failed, other };

// A join started. attempt_count: the failed attempts before it (an auto-join round after failed rounds), else 0.
struct WifiJoinStarted {
  std::string ssid;
  uint32_t attempt_count = 0;
};
struct WifiConnected {};
struct WifiDisconnected {
  DisconnectReason reason;
};
// An auto-join round ended without a link: no saved network found, or none of those found joined.
// failed_round_count: the failed rounds so far, the link's new attempt count.
struct WifiRoundFailed {
  uint32_t failed_round_count;
};
// The device left the network on purpose (its saved network was forgotten) and no saved network is left, or Wi-Fi
// was turned back on: back to no_credentials.
struct WifiLeft {};
// Wi-Fi was turned off: status off until it is turned on (WifiLeft, then a join).
struct WifiTurnedOff {};
using WifiEvent =
    std::variant<WifiJoinStarted, WifiConnected, WifiDisconnected, WifiRoundFailed, WifiLeft, WifiTurnedOff>;

inline constexpr uint32_t kWifiAttemptLimit = 5;

// Current Wi-Fi status, network and attempt count.
struct WifiLink {
  WifiStatus status = WifiStatus::no_credentials;
  std::string ssid;
  uint32_t attempt_count = 0;
  bool has_connected = false;
};

// Joining, or unreachable once attempt_count reaches kWifiAttemptLimit (also for a join that starts after as many).
// A first auth failure (never connected) is wrong_password, which stays until the next join starts.
WifiLink apply_wifi_event(WifiLink link, const WifiEvent& event);
bool can_retry_join(const WifiLink& link);  // true only for joining and unreachable
// A join the user started ended without connecting, for a reason other than the password (that one opens the
// password form): unreachable after its attempts. Not joining, connected, wrong_password or Wi-Fi turned off.
bool is_join_failed(const WifiLink& link);

}  // namespace network
