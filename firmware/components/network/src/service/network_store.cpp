#include "network/service/network_store.h"

#include "shared/service/store_guard.h"

namespace network {
namespace {

constexpr std::string_view kWifiKey = "wifi";

}  // namespace

NetworkStore::NetworkStore(shared::KvStore& store) : store_(store) {}

shared::Result<SavedNetworks> NetworkStore::read_networks() {
  const auto text = store_.read_string(kWifiKey);
  if (!text) {
    return text.error() == shared::Error::not_found ? shared::Result<SavedNetworks>{SavedNetworks{}}
                                                    : std::unexpected(shared::Error::storage_failed);
  }
  auto saved = parse_saved_networks(*text);
  if (!saved && saved.error() == shared::Error::newer_format) is_read_only_ = true;
  return saved;
}

shared::Result<void> NetworkStore::write_networks(const SavedNetworks& saved) {
  if (is_read_only_) return std::unexpected(shared::Error::unsupported);
  if (!is_valid_saved_networks(saved)) return std::unexpected(shared::Error::input_invalid);  // the read would drop it
  return shared::write_if_changed(store_, is_read_only_, kWifiKey, encode_saved_networks(saved));
}

}  // namespace network
