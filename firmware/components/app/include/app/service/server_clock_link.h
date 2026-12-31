#pragma once
// What sync tells the clock (plan 6d): the server's time of each genuine reply, and whether the server has to prove
// its time first. Link before sync.start(); unlink before either goes. Main loop only.
#include <functional>

#include "local_time/service/clock_service.h"
#include "sync/service/changes_channel.h"
#include "sync/service/sync_service.h"

namespace app {

void link_server_clock(server_sync::SyncService& sync, local_time::ClockService& clock);
void unlink_server_clock(server_sync::SyncService& sync);

// The changes channel: a new or ended pairing to the channel. Not the clock: a message's time is not checked against
// the database, so only the pull it starts brings time. Link before channel.start(); unlink stops the channel.
// `after_pairing_changed`: called after the channel heard of it (the shown live state drops the old server's state).
void link_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync,
                          std::function<void(bool is_paired)> after_pairing_changed = {});
void unlink_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync);

}  // namespace app
