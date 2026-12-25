#pragma once
// The clock time of the last full sync ("09:41"), or empty: what the sync state's words take (internal to the app
// slice).
#include <string>

#include "copy/time_text.h"
#include "local_time/model/stockholm_time.h"
#include "sync/model/sync_status.h"

namespace app::ui {

inline std::string get_synced_clock_text(const server_sync::SyncStatus& status) {
  if (!status.synced_at_unix_s) return {};
  return copy::to_clock_text(local_time::to_stockholm(*status.synced_at_unix_s).minute_of_day);
}

}  // namespace app::ui
