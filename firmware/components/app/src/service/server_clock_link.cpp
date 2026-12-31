#include "app/service/server_clock_link.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

namespace app {

void link_server_clock(server_sync::SyncService& sync, local_time::ClockService& clock) {
  sync.on_server_time = [&clock](int64_t unix_ms, int64_t round_trip_ms, std::optional<int64_t> received_uptime_ms) {
    clock.apply_workout_server_time(unix_ms, round_trip_ms, received_uptime_ms);
  };
  sync.on_server_proof_needed = [&clock](bool is_needed) { clock.require_server_proof(is_needed); };
}

void unlink_server_clock(server_sync::SyncService& sync) {
  sync.on_server_time = {};
  sync.on_server_proof_needed = {};
}

void link_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync,
                          std::function<void(bool is_paired)> after_pairing_changed) {
  sync.on_pairing_changed = [&channel, after = std::move(after_pairing_changed)](bool is_paired) {
    if (is_paired) {
      channel.on_paired();
    } else {
      channel.on_unpaired();
    }
    if (after) after(is_paired);
  };
}

void unlink_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync) {
  channel.stop();
  channel.log = {};
  sync.on_pairing_changed = {};
}

}  // namespace app
