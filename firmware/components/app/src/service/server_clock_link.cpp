#include "app/service/server_clock_link.h"

namespace app {

void link_server_clock(server_sync::SyncService& sync, local_time::ClockService& clock) {
  sync.on_server_time = [&clock](int64_t unix_ms, int64_t round_trip_ms) {
    clock.apply_workout_server_time(unix_ms, round_trip_ms);
  };
  sync.on_server_proof_needed = [&clock](bool is_needed) { clock.require_server_proof(is_needed); };
}

void unlink_server_clock(server_sync::SyncService& sync) {
  sync.on_server_time = {};
  sync.on_server_proof_needed = {};
}

}  // namespace app
