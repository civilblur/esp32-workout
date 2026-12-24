#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "network/model/network_list.h"
#include "network/model/wifi_credentials.h"
#include "shared/model/error.h"

namespace network {

inline constexpr size_t kSavedNetworkLimit = 5;

// Networks that joined successfully, newest first: at most kSavedNetworkLimit, one per ssid.
using SavedNetworks = std::vector<WifiCredentials>;

// `joined` moves to the front, with the password it joined with; a sixth network drops the oldest.
SavedNetworks apply_network_joined(SavedNetworks saved, const WifiCredentials& joined);

// Without the network named `ssid`.
SavedNetworks apply_network_forgotten(SavedNetworks saved, std::string_view ssid);

// The saved network named `ssid`; nullptr = not saved.
const WifiCredentials* get_saved_network(const SavedNetworks& saved, std::string_view ssid);

// Whether a read would keep every entry: at most kSavedNetworkLimit, each storable, one per ssid.
bool is_valid_saved_networks(const SavedNetworks& saved);

// The NVS value of key `wifi`: {"v":1,"networks":[{"ssid":"Hemma","password":"…"}]}, newest first.
std::string encode_saved_networks(const SavedNetworks& saved);

// protocol_invalid when the text is not such an object; newer_format when "v" is above 1. An entry that is not storable
// and a repeated ssid are skipped; at most kSavedNetworkLimit are kept.
shared::Result<SavedNetworks> parse_saved_networks(std::string_view text);

// The networks one auto-join round tries, in order: the saved networks the scan found, strongest first; then, when
// the scan found a hidden network (an empty ssid), the saved networks it did not find, newest first, since one of
// them may be that hidden network. Networks in `skipped_ssids` are left out.
std::vector<WifiCredentials> make_join_order(const SavedNetworks& saved, const std::vector<AccessPoint>& scanned,
                                             const std::vector<std::string>& skipped_ssids);

}  // namespace network
