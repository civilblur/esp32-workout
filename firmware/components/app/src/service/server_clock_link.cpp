#include "app/service/server_clock_link.h"

namespace app {

void link_server_clock(server_sync::SyncService&, local_time::ClockService&) {}

void unlink_server_clock(server_sync::SyncService&) {}

}  // namespace app
