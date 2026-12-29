#pragma once
// The app: the thin core the firmware starts on the main loop. Everything runs on the main loop (the scheduler's
// jobs), which on the device holds the LVGL lock. The board is never required here (board requires app): what the app
// needs from the board is handed in by main/app_main as function objects (see app/serial_dispatch.h).
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include "app/model/start_plan.h"
#include "display/service/screen_service.h"
#include "history/service/training_store.h"
#include "home_assistant/model/entity_options.h"
#include "home_assistant/service/ha_media_source.h"
#include "home_assistant/service/ha_service.h"
#include "home_assistant/service/rest_alarm_sender.h"
#include "journal/model/record_time.h"
#include "local_time/service/clock_service.h"
#include "logbook/port/event_log.h"
#include "lvgl.h"
#include "media/port/media_source.h"
#include "network/service/network_service.h"
#include "reminder/service/ha_stats_sender.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"
#include "sync/service/changes_channel.h"
#include "sync/service/sync_service.h"
#include "trigger/service/trigger_service.h"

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
  // Hands the `ha_settings` record's media entities and Alarm speaker to `media` when it is Home Assistant's
  // (home_assistant::HaMediaSource::set_entities, app::to_media_watch): at a normal start and on every change of the
  // record. Empty: none (a made-up player, a safe start).
  std::function<void(const ::home_assistant::MediaWatch&)> set_media_entities = {};
  // Sync with the server (the status bar's word); start_app starts it and tells it the link. A safe start doesn't.
  server_sync::SyncService& sync;
  // Home Assistant: the Settings row and the Home Assistant page show its status and make or end its login. start_app
  // reads its stored session, gives it sync's server address, starts it at the first link up and tells it the link
  // (app/service/ha_start.h); a safe start never does.
  ::home_assistant::HaService& home_assistant;  // qualified: the member's name is the namespace's
  // Home Assistant's status, after the app's own work on it (HaService::on_status_changed is the app's one slot): the
  // device and the simulator hand it to the media source (home_assistant::HaMediaSource::set_status). Empty: none.
  std::function<void(::home_assistant::HaStatus)> on_ha_status = {};
  // Runs the trigger buttons; the session screen asks it for the auto workout music at a new session's first set.
  ::trigger::TriggerService& triggers;
  // The screen's rules (GLOSSARY "Screen timeout", "Sleep schedule", "Auto-dim", "Kept on"): its settings pages, the
  // session screen's hold, the alert wakes and the wake overlay. start_app starts it once HOME first shows (a safe start
  // never does: the backlight stays full).
  display::ScreenService& screen;
  // NVS `display`, where plan 6b kept the Home Assistant choices (display/model/ha_choices.h). They live in the
  // `ha_settings` record now: a normal start moves them there once (app/service/ha_settings_controller.h, ruling R27)
  // and never erases the old keys.
  shared::KvStore& display_store;
  // The time a new record gets (app/model/record_time_source.h).
  std::function<journal::RecordTime()> record_time;
  // The board's restart (the safe start's "Start again" and its 30 min retry). Empty: none.
  std::function<void()> restart = {};
  // The app's own log lines (never a network name or a password). Empty: none.
  std::function<void(std::string_view)> log = {};
  // The records the journal held at the start (history::load_training's count): the boot screen's TRAINING LOG.
  int32_t record_count = 0;
  // The stats sensors to Home Assistant (NVS `ha_notify`). The device and the simulator tell it of a connect and a
  // log-out through on_ha_status (ruling R28); from the first HOME the app asks it to post (app/service/ha_stats_watch.h)
  // and the Home Assistant page says when the stats were refused. nullptr: none (a safe start).
  ::reminder::HaStatsSender* ha_stats = nullptr;
  // NVS `reminder`: the reminder takeover's dismissal (app/service/reminder_takeover.h). nullptr: no takeover (a safe
  // start; the simulator's scenarios that don't look at it).
  shared::KvStore* reminder_store = nullptr;
  // The rest alarm on Home Assistant (GLOSSARY): the app's rest-end watch (app/service/rest_alarm_watch.h) tells it
  // when a rest runs out, the Rest alarm on Home Assistant page's SEND TEST sends through it. nullptr: none (a safe
  // start).
  ::home_assistant::RestAlarmSender* rest_alarm = nullptr;
  // The changes channel: start_app starts it with sync and tells it the link; a safe start never does. None: nullptr
  // (the simulator).
  server_sync::ChangesChannel* changes = nullptr;
};

// What the boot screen knows as the panel comes up.
struct BootStart {
  bool is_safe_start = false;
  int32_t crashes_in_a_row = 0;  // the safe start's RESTARTS
};

// Shows the boot screen (GLOSSARY "Boot screen": the heading "SIBYL SYSTEM OS V<x.y.z>", the reticle, the boot lines)
// as the active screen. The device calls it once the panel is up (under the LVGL lock), the simulator calls it the
// same way. start_app carries it on: the training log's count, the Wi-Fi join, the clock and the verdict, then HOME or
// the Wi-Fi setup pages, whose first screen frees it; a safe start keeps it, with START AGAIN. Returns it.
lv_obj_t* show_boot_screen(const BootStart& start = {});

// Starts the app: the safe start (start_mode safe: every store read-only, no Wi-Fi) or a normal start. Call once, on
// the main loop. Defined in src/ui/start_app.cpp.
void start_app(const AppPorts& ports);

// Stops the running app: every handler and job it left on the main loop does nothing from here, and its screen is freed.
// The simulator calls it between scenarios; the device never does.
void stop_app();

}  // namespace app
