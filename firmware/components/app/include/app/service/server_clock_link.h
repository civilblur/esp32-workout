#pragma once
// What sync tells the clock (plan 6d): the server's time of each genuine reply, and whether the server has to prove
// its time first. Link before sync.start(); unlink before either goes. Main loop only.
#include "local_time/service/clock_service.h"
#include "sync/service/sync_service.h"

namespace app {

void link_server_clock(server_sync::SyncService& sync, local_time::ClockService& clock);
void unlink_server_clock(server_sync::SyncService& sync);

}  // namespace app
