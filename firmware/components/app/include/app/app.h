#pragma once
// The app: the thin core the firmware starts on the main loop. Everything runs on the main loop (the scheduler's
// jobs), which on the device holds the LVGL lock. The board is never required here (board requires app): what the app
// needs from the board is handed in by main/app_main as function objects (see app/serial_dispatch.h).
#include "app/model/start_plan.h"
#include "local_time/service/clock_service.h"
#include "logbook/port/event_log.h"
#include "network/service/network_service.h"
#include "shared/port/kv_store.h"

namespace app {

struct AppPorts {
  network::NetworkService& network;
  shared::KvStore& store;
  local_time::ClockService& clock;
  logbook::EventLog& event_log;
  StartMode start_mode;
};

// Starts the app: the safe start (start_mode safe: every store read-only, no Wi-Fi) or a normal start. Call once, on
// the main loop. Declared here; defined in Task 6 of the firmware base plan (nothing calls it yet).
void start_app(const AppPorts& ports);

}  // namespace app
