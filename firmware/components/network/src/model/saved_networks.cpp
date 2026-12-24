#include "network/model/saved_networks.h"

#include <algorithm>
#include <utility>

#include "shared/model/json.h"

namespace network {
namespace {

constexpr int kVersion = 1;

}  // namespace

SavedNetworks apply_network_joined(SavedNetworks saved, const WifiCredentials& joined) {
  saved = apply_network_forgotten(std::move(saved), joined.ssid);
  saved.insert(saved.begin(), joined);
  if (saved.size() > kSavedNetworkLimit) saved.resize(kSavedNetworkLimit);
  return saved;
}

SavedNetworks apply_network_forgotten(SavedNetworks saved, std::string_view ssid) {
  std::erase_if(saved, [ssid](const WifiCredentials& network) { return network.ssid == ssid; });
  return saved;
}

const WifiCredentials* get_saved_network(const SavedNetworks& saved, std::string_view ssid) {
  const auto found = std::ranges::find(saved, ssid, &WifiCredentials::ssid);
  return found == saved.end() ? nullptr : &*found;
}

bool is_valid_saved_networks(const SavedNetworks& saved) {
  if (saved.size() > kSavedNetworkLimit) return false;
  for (size_t at = 0; at < saved.size(); ++at) {
    if (!is_storable(saved[at])) return false;
    if (std::any_of(saved.begin(), saved.begin() + static_cast<std::ptrdiff_t>(at),
                    [&](const WifiCredentials& earlier) { return earlier.ssid == saved[at].ssid; })) {
      return false;
    }
  }
  return true;
}

std::string encode_saved_networks(const SavedNetworks& saved) {
  shared::Json root{cJSON_CreateObject()};
  cJSON_AddNumberToObject(root.get(), "v", kVersion);
  cJSON* list = cJSON_AddArrayToObject(root.get(), "networks");
  for (const WifiCredentials& network : saved) {
    cJSON* entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "ssid", network.ssid.c_str());
    cJSON_AddStringToObject(entry, "password", network.password.c_str());
    cJSON_AddItemToArray(list, entry);
  }
  return shared::to_json_text(*root);
}

shared::Result<SavedNetworks> parse_saved_networks(std::string_view text) {
  auto root = shared::parse_json(text);
  if (!root) return std::unexpected(root.error());
  const cJSON* object = root->get();
  if (!cJSON_IsObject(object)) return std::unexpected(shared::Error::protocol_invalid);
  const auto version = shared::get_json_number(object, "v");
  if (!version || !(*version >= 1)) return std::unexpected(shared::Error::protocol_invalid);
  if (*version > kVersion) return std::unexpected(shared::Error::newer_format);
  const cJSON* list = shared::get_json_array(object, "networks");
  if (list == nullptr) return std::unexpected(shared::Error::protocol_invalid);
  SavedNetworks saved;
  const cJSON* entry = nullptr;
  cJSON_ArrayForEach(entry, list) {
    const auto ssid = shared::get_json_string(entry, "ssid");
    if (!ssid) continue;
    WifiCredentials network{*ssid, shared::get_json_string(entry, "password").value_or("")};
    if (!is_storable(network) || get_saved_network(saved, network.ssid) != nullptr) continue;
    saved.push_back(std::move(network));
    if (saved.size() == kSavedNetworkLimit) break;
  }
  return saved;
}

std::vector<WifiCredentials> make_join_order(const SavedNetworks& saved, const std::vector<AccessPoint>& scanned,
                                             const std::vector<std::string>& skipped_ssids) {
  const auto is_skipped = [&](const WifiCredentials& network) {
    return std::ranges::find(skipped_ssids, network.ssid) != skipped_ssids.end();
  };
  std::vector<WifiCredentials> order;
  for (const AccessPoint& access_point : make_network_list(scanned)) {  // strongest first, one per ssid
    const WifiCredentials* network = get_saved_network(saved, access_point.ssid);
    if (network != nullptr && !is_skipped(*network)) order.push_back(*network);
  }
  const bool has_hidden_network =
      std::ranges::any_of(scanned, [](const AccessPoint& access_point) { return access_point.ssid.empty(); });
  if (!has_hidden_network) return order;
  for (const WifiCredentials& network : saved) {
    if (!is_skipped(network) && std::ranges::find(order, network) == order.end()) order.push_back(network);
  }
  return order;
}

}  // namespace network
