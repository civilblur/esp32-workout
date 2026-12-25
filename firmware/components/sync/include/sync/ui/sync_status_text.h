#pragma once
// The words of the sync state, from the copy table. Pure: no LVGL.

#include <string>
#include <string_view>

#include "sync/model/sync_status.h"

namespace server_sync {

// The status bar's word, first match: NOT PAIRED, SYNC STOPPED (refused or journal full), 3 WAITING, OFFLINE, SYNCED,
// or empty (paired, no cycle ended yet).
std::string make_status_word(const SyncStatus& status);

// Settings → Server's value: Not paired, Server unreachable, Refused by the server, Journal full, 3 waiting,
// Synced 07:30 (Synced without a clock text), Paired.
std::string make_server_value(const SyncStatus& status, std::string_view synced_clock_text);

}  // namespace server_sync
