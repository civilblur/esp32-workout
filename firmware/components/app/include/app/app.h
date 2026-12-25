#pragma once
// The app: the thin core the firmware starts on the main loop. Everything runs on the main loop (the scheduler's
// jobs), which on the device holds the LVGL lock. The board is never required here (board requires app): what the app
// needs from the board is handed in by main/app_main as function objects (see app/serial_dispatch.h).
#include <functional>
#include <string_view>

#include "app/model/start_plan.h"
#include "history/service/training_store.h"
#include "journal/model/record_time.h"
#include "local_time/service/clock_service.h"
#include "logbook/port/event_log.h"
#include "lvgl.h"
#include "media/port/media_source.h"
#include "network/service/network_service.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace app {

struct AppPorts {
  network::NetworkService& network;
  shared::KvStore& store;
  local_time::ClockService& clock;
  logbook::EventLog& event_log;
  StartMode start_mode;
  // The one main loop (the setup's join timeout, the clock line's minute, the safe start's retry).
  shared::Scheduler& scheduler;
  // The wall clock (Unix seconds) the status bar's clock line reads; shown only while `clock` knows the time.
  const shared::Clock& wall_clock;
  // The training data, loaded (history::load_training) before start_app. In a safe start its journal is read-only.
  history::TrainingStore& training;
  // The music player behind MUSIC and the session's media bar.
  media::MediaSource& media;
  // The time a new record gets (app/model/record_time_source.h).
  std::function<journal::RecordTime()> record_time;
  // The board's restart (the safe start's "Start again" and its 30 min retry). Empty: none.
  std::function<void()> restart = {};
  // The app's own log lines (never a network name or a password). Empty: none.
  std::function<void(std::string_view)> log = {};
};

// Shows the boot screen, the heading "SIBYL SYSTEM OS V<x.y.z>", as the active screen. The device calls it once the
// panel is up (under the LVGL lock), the simulator calls it the same way; start_app frees it once its first screen is
// up. Returns it.
lv_obj_t* show_boot_screen();

// Starts the app: the safe start (start_mode safe: every store read-only, no Wi-Fi) or a normal start. Call once, on
// the main loop. Defined in src/ui/start_app.cpp.
void start_app(const AppPorts& ports);

// Stops the running app: every handler and job it left on the main loop does nothing from here, and its screen is freed.
// The simulator calls it between scenarios; the device never does.
void stop_app();

}  // namespace app
