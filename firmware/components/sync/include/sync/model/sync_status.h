#pragma once
// The sync state (GLOSSARY "Sync state"): what the status word and Settings → Server show. Pure.

#include <cstdint>
#include <optional>

namespace server_sync {

enum class SyncState {
  not_paired,    // no token, or the server said 401
  paired,        // a token, and no cycle has ended this run (or only one that could not pull)
  synced,        // the last cycle ended with everything sent and pulled
  offline,       // the last cycle couldn't reach the server
  refused,       // the server refuses what the device sends or asks
  journal_full,  // pulled records find no room in the journal
};

struct SyncStatus {
  SyncState state = SyncState::not_paired;
  bool is_rejected = false;  // not_paired because the server said 401 (the token stays until a new pairing)
  uint64_t waiting_count = 0;  // own records the server doesn't have yet
  std::optional<int64_t> synced_at_unix_s;
  int32_t refused_record_count = 0;  // GLOSSARY "Refused record"

  bool operator==(const SyncStatus&) const = default;
};

}  // namespace server_sync
