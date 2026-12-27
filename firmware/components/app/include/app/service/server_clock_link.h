#pragma once
// What sync tells the clock (plan 6d): the server's time of each genuine reply, and whether the server has to prove
// its time first. Link before sync.start(); unlink before either goes. Main loop only.
#include "local_time/service/clock_service.h"
#include "sync/service/changes_channel.h"
#include "sync/service/sync_service.h"

namespace app {

void link_server_clock(server_sync::SyncService& sync, local_time::ClockService& clock);
void unlink_server_clock(server_sync::SyncService& sync);

// The changes channel: its message's time to the clock as a reply's (ruling R2: round trip 0, no database id to check;
// the clock's own guards still apply), and a new or ended pairing to the channel. Link before channel.start(); unlink
// stops the channel.
void link_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync,
                          local_time::ClockService& clock);
void unlink_changes_channel(server_sync::ChangesChannel& channel, server_sync::SyncService& sync);

}  // namespace app
