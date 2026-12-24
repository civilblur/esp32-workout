#pragma once
// The first-run setup's order (REQUIREMENTS H4; Wi-Fi only): pure, so every path through it is host-tested.
// next_setup_state moves one step; the screens and the network are SetupController's (app/src/ui).
//
//   boot_with_network → joining → done            (a saved network: HOME at once, joined or not). Since the boot
//   screen does the start-up join (app/model/boot_sequence.h), this path is reached only by a race: a network saved
//   (serial wifi-join) during the boot screen's NOT SET UP hold.
//   boot_without_network → wifi_list → (wifi_password → joining | joining for an open network)
//   joining → done (connected)
//           | wifi_password (the router refused the password the owner typed: the page returns with the error)
//           | wifi_unusable (failed or no answer in kJoinTimeoutMs; an open network's refusal too)
//   a saved network at boot: a failed join, a wrong password or no answer also ends in done (HOME); the network
//   keeps retrying in the background, and the list shows only when no network is saved
//   any step but done: link_connected → done   (the link came up late, e.g. a router booting slowly)
//   wifi_unusable, wifi_password: back → wifi_list
//   wifi_unusable: try again → joining (a password join stays one)
//
// Nothing waits for the clock: joined Wi-Fi with no internet (the clock not synced) is `done` all the same.
// An event a step doesn't take changes nothing (a late join answer after the timeout, a back while joining).
#include <cstdint>
#include <string_view>
#include <variant>

#include "network/service/network_service.h"

namespace app {

enum class SetupStep { wifi_list, wifi_password, wifi_unusable, joining, done };

struct SetupState {
  SetupStep step = SetupStep::wifi_list;
  bool is_clock_synced = false;  // kept for the controller; no step waits for it
  bool is_saved_network_at_boot = false;  // BootWithNetwork was seen: a failed join then ends in done, not the list
  bool is_password_join = false;  // the join in progress uses the password the owner typed (a refusal returns to it)
};

struct BootWithoutNetwork {};
struct BootWithNetwork {};
struct NetworkPicked {
  bool is_locked = true;
};
struct PasswordEntered {};
struct TryAgain {};
struct JoinDone {
  network::JoinResult result = network::JoinResult::failed;
};
struct JoinTimedOut {};
struct LinkConnected {};  // the network reports a connected link (also after the timeout: a slow router)
struct Back {};

using SetupEvent = std::variant<BootWithoutNetwork, BootWithNetwork, NetworkPicked, PasswordEntered, TryAgain,
                                JoinDone, JoinTimedOut, LinkConnected, Back>;

// How long `joining` may last: the controller posts JoinTimedOut when it lasts that long.
inline constexpr std::uint32_t kJoinTimeoutMs = 20000;

SetupState next_setup_state(SetupState state, const SetupEvent& event);

// The step's name as the enum has it ("wifi_list" …), for the device log's `setup step <name>`.
std::string_view to_step_name(SetupStep step);

}  // namespace app
