// The real app on the demo sources (see sim_app.h).
#include "sim_app.h"

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "app/app.h"
#include "app/find_label.h"
#include "app/model/record_time_source.h"
#include "app_shell/model/app_tabs.h"
#include "copy/copy.h"
#include "demo/demo_home_assistant.h"
#include "demo/demo_media_source.h"
#include "demo/demo_sync_server.h"
#include "demo/demo_ws_client.h"
#include "sync/service/changes_channel.h"
#include "demo/demo_system_time.h"
#include "demo/demo_training.h"
#include "demo/demo_wifi_radio.h"
#include "demo/memory_journal_files.h"
#include "display/model/display_settings.h"
#include "display/model/ha_choices.h"
#include "display/model/screen_rotation.h"
#include "display/service/screen_service.h"
#include "history/service/load_training.h"
#include "home_assistant/model/ha_session.h"
#include "home_assistant/service/ha_media_source.h"
#include "home_assistant/service/ha_service.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "local_time/model/stockholm_time.h"
#include "logbook/port/event_log.h"
#include "lvgl.h"
#include "media/service/no_media_source.h"
#include "network/service/network_store.h"
#include "reminder/service/ha_stats_sender.h"
#include "home_assistant/service/rest_alarm_sender.h"
#include "settings/model/settings_rules.h"
#include "shared/service/read_only_kv_store.h"
#include "sim_display.h"
#include "sim_main_loop.h"
#include "sim_memory_kv_store.h"
#include "sim_tab_check.h"
#include "sync/model/server_address.h"
#include "sync/service/sync_service.h"
#include "trigger/service/trigger_service.h"
#include "ui_kit/tokens.h"

namespace sim {
namespace {

constexpr int32_t kSettleMs = 3'000;
constexpr int32_t kRunningSetCount = 4;
constexpr std::string_view kSyncServerAddress = "192.168.8.178:8787";
constexpr uint32_t kSyncReplyDelayMs = 300;

journal::WriterId make_sim_writer_id() {
  return journal::RecordId::parse_hex("5157515751575157515751575157aaaa").value();
}

// What a restart keeps: the NVS namespaces, the journal's files, and the sync server (it is not on the device).
struct SimDisks {
  SimMemoryKvStore app, network, clock, sync, home_assistant, display, trigger, ha_notify, reminder_takeover;
  demo::MemoryJournalFiles journal_files;
  demo::DemoSyncServer server{SimMainLoop::get()};
  demo::DemoHomeAssistant ha{SimMainLoop::get()};
};
std::shared_ptr<SimDisks> last_disks;

// The appearance the run was started with (sim_main).
ui_kit::Appearance get_run_appearance() {
  const char* light = std::getenv("SIM_LIGHT");
  return light != nullptr && std::string_view(light) == "1" ? ui_kit::Appearance::light : ui_kit::Appearance::dark;
}

struct AppRun {
  explicit AppRun(std::shared_ptr<SimDisks> kept) : disks(std::move(kept)) {}
  std::shared_ptr<SimDisks> disks;
  SimMemoryKvStore& app = disks->app;
  SimMemoryKvStore& network = disks->network;
  SimMemoryKvStore& clock = disks->clock;
  SimMemoryKvStore& sync_values = disks->sync;
  SimMemoryKvStore& ha_values = disks->home_assistant;
  SimMemoryKvStore& display_values = disks->display;
  SimMemoryKvStore& trigger_values = disks->trigger;
  SimMemoryKvStore& ha_notify_values = disks->ha_notify;
  SimMemoryKvStore& reminder_values = disks->reminder_takeover;
  demo::MemoryJournalFiles& journal_files = disks->journal_files;
  // What a safe start hands out instead, as app_main does.
  shared::ReadOnlyKvStore app_read_only{app}, network_read_only{network}, clock_read_only{clock},
      sync_read_only{sync_values}, ha_read_only{ha_values}, display_read_only{display_values},
      trigger_read_only{trigger_values}, ha_notify_read_only{ha_notify_values}, reminder_read_only{reminder_values};
  shared::KvStore* app_store = &app;
  std::unique_ptr<journal::Journal> journal;
  std::unique_ptr<journal::InlineJournalWriter> journal_writer;
  std::unique_ptr<history::TrainingStore> training;
  logbook::NullEventLog event_log;
  std::unique_ptr<demo::DemoSystemTime> time;
  std::unique_ptr<demo::DemoWifiRadio> radio;
  std::unique_ptr<network::NetworkService> network_service;
  std::unique_ptr<local_time::ClockService> clock_service;
  std::unique_ptr<server_sync::SyncService> sync;
  demo::DemoWsClient changes_ws;  // the changes channel's socket: a scenario plays the server
  std::unique_ptr<server_sync::ChangesChannel> changes;  // after sync: freed first
  std::unique_ptr<home_assistant::HaService> ha;
  std::unique_ptr<reminder::HaStatsSender> ha_stats;  // after ha: freed first (its answers come through ha)
  std::unique_ptr<home_assistant::RestAlarmSender> rest_alarm;  // after ha too
  std::unique_ptr<media::MediaSource> media;  // after ha: an HaMediaSource stops its watch on it when freed
  home_assistant::HaMediaSource* ha_media = nullptr;  // `media` when it is Home Assistant's (AppPorts::on_ha_status)
  std::unique_ptr<display::ScreenService> screen;
  std::unique_ptr<trigger::TriggerService> triggers;
  float backlight_pct = 100;  // the level the screen service last gave the board
  std::vector<std::string> log;
  std::string stores_at_start;
  int32_t record_count = 0;  // the journal's records at the start (the boot screen's TRAINING LOG)
};
std::unique_ptr<AppRun> app_run;
std::vector<std::string> last_log;  // kept after stop_sim_app, for a check that reads it

// The journal as the device had it before this start: written by a writable journal of its own.
void write_demo_journal(demo::MemoryJournalFiles& files, const AppStart& start, int64_t now_ms) {
  const bool has_history = start.history == AppStart::History::demo;
  const bool has_year = start.history == AppStart::History::year;
  if (!has_history && !has_year && !start.running_minutes_ago && start.extra_records.empty() && !start.sync.is_acked) {
    return;
  }
  journal::Journal journal{files, false};
  journal::InlineJournalWriter writer{journal, SimMainLoop::get()};
  history::TrainingStore store{writer};
  if (!history::load_training(journal, store, make_sim_writer_id)) {
    return set_sim_scenario_failed("sim app: the demo journal did not open");
  }
  if (has_history) demo::fill_demo_history(journal, store, now_ms, start.last_session_days_ago);
  if (has_year) demo::fill_demo_year(journal, store, now_ms);
  if (start.running_minutes_ago) {
    demo::start_demo_session(journal, store, now_ms, *start.running_minutes_ago, kRunningSetCount);
  }
  if (!start.extra_records.empty() && !journal.append(start.extra_records, journal::AppendKind::edit)) {
    set_sim_scenario_failed("sim app: the extra records were not written");
  }
  if (start.sync.is_acked && !journal.write_sync_marks({.acked_seq = journal.get_last_seq()})) {
    set_sim_scenario_failed("sim app: the sync marks were not written");
  }
}

// The journal and the training store the app gets, with the start's faults.
void open_sim_training(AppRun& run, const AppStart& start, bool is_read_only) {
  demo::MemoryJournalFiles& files = run.journal_files;
  if (start.is_journal_full) {
    // Full once a journal has been made there (meta.json written), so it is full, not unavailable, without a history
    // too; then opened again, so its status says so.
    journal::Journal first{files, false};
    (void)first.open(make_sim_writer_id, [](const journal::Record&) {});
    files.set_capacity(files.get_usage()->total_bytes - files.get_usage()->free_bytes);
  }
  files.set_unreadable(start.is_journal_unavailable);
  run.journal = std::make_unique<journal::Journal>(files, is_read_only || start.is_journal_read_only);
  run.journal_writer = std::make_unique<journal::InlineJournalWriter>(*run.journal, SimMainLoop::get());
  run.training = std::make_unique<history::TrainingStore>(*run.journal_writer);
  // An unreadable journal stays unavailable; the store keeps the seeds.
  (void)history::load_training(*run.journal, *run.training, make_sim_writer_id, &run.record_count);
  files.set_failing(start.is_journal_failing);
}

// The choices as plan 6b left them in NVS `display` on a board not yet started on 6c: the app's start moves them into
// the ha_settings record (app/service/ha_settings_controller.h), so every scenario that sets them runs the move.
void write_moved_from_choices(shared::KvStore& store, const display::HaChoices& choices) {
  shared::SettingsStore settings{store};
  const auto write_entity = [&settings](const shared::Setting<std::string>& id_setting,
                                        const shared::Setting<std::string>& name_setting,
                                        const std::optional<home_assistant::EntityOption>& option) {
    return settings.write_setting(id_setting, option ? std::string(option->entity_id) : std::string()) &&
           settings.write_setting(name_setting, option ? std::string(option->name) : std::string());
  };
  if (!write_entity(display::kPresenceEntitySetting, display::kPresenceNameSetting, choices.presence) ||
      !write_entity(display::kReferenceLightEntitySetting, display::kReferenceLightNameSetting, choices.light) ||
      !settings.write_setting(display::kReferenceMaxSetting, choices.reference_max_pct)) {
    set_sim_scenario_failed("sim app: the Home Assistant choices were not written");
  }
}

}  // namespace

void stop_sim_app() {
  app::stop_app();
  SimMainLoop::get().clear();
  // A scenario that changed the theme or the screen rotation never leaks it into the next one.
  if (app_run) ui_kit::set_appearance(get_run_appearance());
  set_sim_rotation_deg(0);
  app_run.reset();
}

void start_sim_app(const AppStart& start) {
  stop_sim_app();
  SimMainLoop& loop = SimMainLoop::get();
  loop.start();
  const bool keeps_stores = start.keeps_stores && last_disks != nullptr;
  if (!keeps_stores) last_disks = std::make_shared<SimDisks>();
  app_run = std::make_unique<AppRun>(last_disks);
  AppRun& run = *app_run;
  const bool is_light = start.is_light || get_run_appearance() == ui_kit::Appearance::light;
  if (!keeps_stores && is_light) (void)settings::write_theme(run.app, settings::Theme::light);
  if (!keeps_stores && start.has_saved_network) {
    network::NetworkStore store{run.network};
    (void)store.write_networks({{"Hemma", std::string(demo::kDemoWifiPassword)}});
  }
  const int64_t start_s = local_time::from_stockholm({2026, 12, 24}, 9 * 60 + 41, 0, 0);
  run.time = std::make_unique<demo::DemoSystemTime>(start_s, loop, loop, start.is_clock_set);
  run.radio = std::make_unique<demo::DemoWifiRadio>(loop);
  run.radio->set_router_down(!start.has_wifi);
  for (const network::AccessPoint& extra : start.extra_networks) run.radio->add_network(extra);
  demo::DemoSyncServer& server = run.disks->server;
  server.reply_delay_ms = kSyncReplyDelayMs;
  server.is_reachable = start.sync.is_reachable;
  server.server_time_ms = start_s * 1000;
  if (!keeps_stores && (start.sync.is_paired || start.sync.has_address)) {
    const auto address = server_sync::parse_server_address(kSyncServerAddress);
    if (!address || !run.sync_values.write_string("server", server_sync::to_shown_text(*address)) ||
        (start.sync.is_paired && !run.sync_values.write_string("token", server.issue_token()))) {
      set_sim_scenario_failed("sim app: the pairing was not written");
    }
  }
  demo::DemoHomeAssistant& ha = run.disks->ha;
  ha.is_reachable = start.ha.is_reachable;
  ha.asks_two_factor = start.ha.asks_two_factor;
  ha.is_discoverable = start.ha.is_discoverable;
  ha.is_admin = start.ha.is_admin;
  if (!keeps_stores && start.ha.is_logged_in) {
    const home_assistant::HaSession session{std::string(demo::kDemoHaUrl), std::string(demo::kDemoHaUsername),
                                            "demo-access", "demo-refresh", start_s + 86'400};
    if (!run.ha_values.write_string("login", home_assistant::encode_login_record(session)) ||
        !run.ha_values.write_string("tokens", home_assistant::encode_token_record(session))) {
      set_sim_scenario_failed("sim app: the Home Assistant session was not written");
    }
  }
  if (!keeps_stores) write_demo_journal(run.journal_files, start, start_s * 1000);
  run.stores_at_start = describe_sim_stores();
  // One source for "read-only", the journal's too, as app_main.
  const bool is_read_only =
      app::make_start_plan({.is_safe_start = start.is_safe_start}).is_stores_read_only;
  open_sim_training(run, start, is_read_only);
  if (is_read_only) run.app_store = &run.app_read_only;
  shared::KvStore& network_store = is_read_only ? static_cast<shared::KvStore&>(run.network_read_only) : run.network;
  shared::KvStore& clock_store = is_read_only ? static_cast<shared::KvStore&>(run.clock_read_only) : run.clock;
  run.network_service = std::make_unique<network::NetworkService>(*run.radio, network_store, loop);
  run.clock_service = std::make_unique<local_time::ClockService>(*run.time, loop, clock_store, *run.time);
  // The theme, then the boot screen, as app_main does once the panel is up.
  ui_kit::set_appearance(settings::read_theme(run.app) == settings::Theme::light ? ui_kit::Appearance::light
                                                                                 : ui_kit::Appearance::dark);
  const auto log_line = [](std::string_view line) {
    if (app_run) app_run->log.emplace_back(line);
  };
  const auto record_time = app::make_record_time_source(*run.clock_service, *run.time, *run.journal_writer);
  shared::KvStore& sync_store = is_read_only ? static_cast<shared::KvStore&>(run.sync_read_only) : run.sync_values;
  run.sync = std::make_unique<server_sync::SyncService>(server_sync::SyncPorts{.http = server,
                                                                               .journal = *run.journal_writer,
                                                                               .training = *run.training,
                                                                               .store = sync_store,
                                                                               .scheduler = loop,
                                                                               .record_time = record_time,
                                                                               .device_name = "SIBYL-SIM",
                                                                               .log = log_line});
  run.changes = std::make_unique<server_sync::ChangesChannel>(
      run.changes_ws, *run.sync, loop, [sync = run.sync.get()] { return sync->get_channel_target(); });
  shared::KvStore& ha_store = is_read_only ? static_cast<shared::KvStore&>(run.ha_read_only) : run.ha_values;
  run.ha = std::make_unique<home_assistant::HaService>(ha.get_http(), ha.get_ws(), ha.get_discovery(), ha_store,
                                                       *run.time, loop);
  run.ha->log = log_line;
  shared::KvStore& ha_notify_store =
      is_read_only ? static_cast<shared::KvStore&>(run.ha_notify_read_only) : run.ha_notify_values;
  run.ha_stats = std::make_unique<reminder::HaStatsSender>(*run.ha, ha_notify_store, [ha = run.ha.get()] {
    return home_assistant::HaLogin{.ha_url = ha->get_ha_url(), .username = ha->get_username()};
  });
  run.rest_alarm = std::make_unique<home_assistant::RestAlarmSender>(*run.ha, loop);
  run.rest_alarm->log = log_line;
  run.rest_alarm->get_server_url = [sync = run.sync.get()] {  // sync is freed after rest_alarm
    const std::optional<server_sync::ServerAddress> address = sync->get_server_address();
    return address ? server_sync::to_base_url(*address) : std::string();
  };
  // On the scheduler's clock: the sim jumps it without LVGL's tick, so LVGL's inactive time alone stays small and
  // a ringing sound would read as tapped (STOP TEST's Stopped. in place of Sent to …).
  run.rest_alarm->get_touch_idle_ms = [] {
    static uint32_t seen_activity_tick = 0;
    static int64_t touched_at_ms = 0;
    static bool has_seen = false;
    const uint32_t inactive = lv_display_get_inactive_time(nullptr);
    const uint32_t activity_tick = lv_tick_get() - inactive;
    const int64_t now_ms = SimMainLoop::get().get_uptime_ms();
    if (!has_seen || activity_tick != seen_activity_tick) {  // a touch since the last look
      has_seen = true;
      seen_activity_tick = activity_tick;
      touched_at_ms = now_ms - inactive;
    }
    return now_ms - touched_at_ms;
  };
  // As app_main: Home Assistant's media player from the ha_settings record, none in a safe start.
  if (start.has_media) {
    run.media = std::make_unique<demo::DemoMediaSource>(loop);
  } else if (start.is_safe_start) {
    run.media = std::make_unique<media::NoMediaSource>();
  } else {
    auto ha_media = std::make_unique<home_assistant::HaMediaSource>(*run.ha, *run.time, loop);
    run.ha_media = ha_media.get();  // the record's entities come through AppPorts::set_media_entities
    run.rest_alarm->get_speaker_content_id = [](std::string_view entity_id) {
      return app_run && app_run->ha_media ? app_run->ha_media->get_speaker_content_id(entity_id) : std::string();
    };
    run.media = std::move(ha_media);
  }
  shared::KvStore* reminder_store =
      is_read_only ? static_cast<shared::KvStore*>(&run.reminder_read_only) : &run.reminder_values;
  if (start.rotation_deg &&
      !shared::SettingsStore{run.display_values}.write_setting(display::kScreenRotationSetting, *start.rotation_deg)) {
    set_sim_scenario_failed("sim app: the screen rotation was not written");
  }
  shared::KvStore& display_store =
      is_read_only ? static_cast<shared::KvStore&>(run.display_read_only) : run.display_values;
  // As app_main's: the last touch from LVGL (the finger, the window's mouse), the clock's Stockholm minute.
  run.screen = std::make_unique<display::ScreenService>(
      *run.ha, display_store, loop, loop,
      [](float level_pct) {
        if (app_run) app_run->backlight_pct = level_pct;
      },
      [] { return static_cast<int64_t>(lv_display_get_inactive_time(nullptr)); },
      [] { return app_run && app_run->clock_service->is_known(); },
      [] { return app_run ? local_time::to_stockholm(app_run->time->get_unix_s()).minute_of_day : 0; });
  if (start.ha_choices) write_moved_from_choices(run.display_values, *start.ha_choices);
  run.screen->set_rotation = set_sim_rotation_deg;
  // As app_main: the stored rotation before the first screen.
  set_sim_rotation_deg(display::read_rotation_deg(shared::SettingsStore{run.display_values}));
  shared::KvStore& trigger_store =
      is_read_only ? static_cast<shared::KvStore&>(run.trigger_read_only) : run.trigger_values;
  run.triggers = std::make_unique<trigger::TriggerService>(*run.ha, trigger_store, loop);
  app::show_boot_screen({.is_safe_start = start.is_safe_start, .crashes_in_a_row = start.is_safe_start ? 3 : 0});
  if (start.stops_at_boot_screen) return;
  app::start_app({.network = *run.network_service,
                  .store = *run.app_store,
                  .clock = *run.clock_service,
                  .event_log = run.event_log,
                  .start_mode = start.is_safe_start ? app::StartMode::safe : app::StartMode::normal,
                  .scheduler = loop,
                  .wall_clock = *run.time,
                  .training = *run.training,
                  .media = *run.media,
                  .set_media_entities =
                      [](const home_assistant::MediaWatch& watch) {
                        if (app_run && app_run->ha_media) app_run->ha_media->set_entities(watch);
                      },
                  .sync = *run.sync,
                  .home_assistant = *run.ha,
                  .on_ha_status =
                      [](home_assistant::HaStatus status) {
                        if (!app_run) return;
                        if (app_run->ha_media) app_run->ha_media->set_status(status);
                        // As app_main: a connect and a log-out to the stats sender (ruling R28).
                        if (status == home_assistant::HaStatus::connected) app_run->ha_stats->on_connected();
                        if (status == home_assistant::HaStatus::logged_out) app_run->ha_stats->on_logged_out();
                      },
                  .triggers = *run.triggers,
                  .screen = *run.screen,
                  .display_store = display_store,
                  .record_time = record_time,
                  .restart = [] {},
                  .log = log_line,
                  .record_count = run.record_count,
                  .ha_stats = start.is_safe_start ? nullptr : run.ha_stats.get(),
                  .reminder_store = start.is_safe_start || !start.has_reminder_takeover ? nullptr : reminder_store,
                  // Starts Home Assistant at the first link up.
                  .rest_alarm = start.is_safe_start ? nullptr : run.rest_alarm.get(),
                  .changes = start.is_safe_start ? nullptr : run.changes.get()});
  advance_sim_app(start.settle_ms.value_or(kSettleMs));
}

void advance_sim_app(int64_t ms) { SimMainLoop::get().advance_ms(ms); }

void run_sim_frames(int64_t ms) {
  constexpr uint32_t kFrameMs = 16;
  for (int64_t elapsed = 0; elapsed < ms; elapsed += kFrameMs) {
    lv_tick_inc(kFrameMs);
    lv_timer_handler();
  }
}

demo::DemoWifiRadio* get_sim_radio() { return app_run ? app_run->radio.get() : nullptr; }

shared::KvStore* get_sim_app_store() { return app_run ? app_run->app_store : nullptr; }
shared::KvStore* get_sim_reminder_store() { return app_run ? &app_run->reminder_values : nullptr; }

history::TrainingStore* get_sim_training() { return app_run ? app_run->training.get() : nullptr; }

media::MediaSource* get_sim_media() { return app_run ? app_run->media.get() : nullptr; }

demo::DemoSyncServer* get_sim_sync_server() { return app_run ? &app_run->disks->server : nullptr; }
demo::DemoWsClient* get_sim_changes_socket() { return app_run ? &app_run->changes_ws : nullptr; }
int64_t get_sim_unix_ms() { return app_run ? app_run->time->get_unix_ms() : 0; }

demo::DemoHomeAssistant* get_sim_home_assistant() { return app_run ? &app_run->disks->ha : nullptr; }

home_assistant::HaService* get_sim_ha_service() { return app_run ? app_run->ha.get() : nullptr; }

display::ScreenService* get_sim_screen() { return app_run ? app_run->screen.get() : nullptr; }

float get_sim_backlight_pct() { return app_run ? app_run->backlight_pct : 100; }

journal::JournalWriter* get_sim_journal_writer() { return app_run ? app_run->journal_writer.get() : nullptr; }

void set_sim_network_store_refusing(bool is_refusing) {
  if (app_run) app_run->network.set_refusing(is_refusing);
}

SimStores get_sim_stores() {
  if (!app_run) return {};
  return {.app = &app_run->app,
          .network = &app_run->network,
          .clock = &app_run->clock,
          .sync = &app_run->sync_values,
          .display = &app_run->display_values,
          .journal = &app_run->journal_files};
}

std::string describe_sim_stores() {
  if (!app_run) return {};
  std::string held;
  for (const SimMemoryKvStore* store :
       {&app_run->app, &app_run->network, &app_run->clock, &app_run->sync_values, &app_run->display_values,
        &app_run->trigger_values, &app_run->ha_notify_values, &app_run->reminder_values}) {
    held += "[nvs]";
    for (const auto& [key, value] : store->get_values()) held += " " + key + "=" + value;
  }
  for (const std::string& name : app_run->journal_files.list_files().value_or(std::vector<std::string>{})) {
    held += " [" + name + "] " + app_run->journal_files.read_file(name).value_or("unreadable");
  }
  return held;
}

const std::string& get_sim_stores_at_start() {
  static const std::string kNone;
  return app_run ? app_run->stores_at_start : kNone;
}

const std::vector<std::string>& get_sim_app_log() { return app_run ? app_run->log : last_log; }

lv_obj_t* find_sim_tap_target(std::string_view text) {
  const auto centre = app::find_label_centre(text);
  if (!centre) return nullptr;
  lv_point_t point = *centre;
  // A layer with content on the top layer (the reminder takeover) takes the press first, as on the panel; the empty
  // wake overlay is left to the scenarios that tap through it.
  lv_obj_t* target = nullptr;
  lv_obj_t* top = lv_layer_top();
  for (int32_t index = static_cast<int32_t>(lv_obj_get_child_count(top)) - 1; index >= 0 && target == nullptr; --index) {
    lv_obj_t* child = lv_obj_get_child(top, index);
    if (lv_obj_get_child_count(child) > 0) target = lv_indev_search_obj(child, &point);
  }
  if (target == nullptr) target = lv_indev_search_obj(lv_screen_active(), &point);
  while (target != nullptr && !lv_obj_has_flag(target, LV_OBJ_FLAG_CLICKABLE)) target = lv_obj_get_parent(target);
  if (target == nullptr || lv_obj_get_parent(target) == nullptr) return nullptr;
  // A scroll column takes presses only to scroll (ui_kit::make_scroll_column).
  const bool is_column = lv_obj_has_flag(target, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_scroll_dir(target) == LV_DIR_VER;
  return is_column || lv_obj_has_state(target, LV_STATE_DISABLED) ? nullptr : target;
}

bool tap_sim_text(std::string_view text) {
  lv_obj_t* target = find_sim_tap_target(text);
  if (target == nullptr) {
    set_sim_scenario_failed("app: nothing to tap at '" + std::string(text) + "'");
    return false;
  }
  lv_obj_send_event(target, LV_EVENT_CLICKED, nullptr);
  return true;
}

namespace {

bool has_logged(std::string_view line) {
  for (const std::string& logged : get_sim_app_log()) {
    if (logged == line) return true;
  }
  return false;
}

const char* to_tab_word(app_shell::AppTab tab) {
  switch (tab) {
    case app_shell::AppTab::home: return "home";
    case app_shell::AppTab::routines: return "routines";
    case app_shell::AppTab::stats: return "stats";
    case app_shell::AppTab::music: return "music";
    case app_shell::AppTab::settings: return "settings";
  }
  return "?";
}

}  // namespace

void check_app_tabs() {
  const auto order = {app_shell::AppTab::routines, app_shell::AppTab::stats, app_shell::AppTab::music,
                      app_shell::AppTab::settings, app_shell::AppTab::home};
  for (const app_shell::AppTab tab : order) {
    std::string label;
    for (const app_shell::AppTabSpec& spec : app_shell::get_app_tabs()) {
      if (spec.tab == tab) label = std::string(copy::get_copy(spec.label, copy::Language::en));
    }
    if (!app::find_label_centre(label)) {
      set_sim_scenario_failed("app tabs: no label '" + label + "' on the screen");
      return;
    }
    if (!tap_sim_text(label)) return;
    advance_sim_app(100);
    lv_obj_update_layout(lv_screen_active());
    if (!has_logged(std::string("app: tab ") + to_tab_word(tab)) && tab != app_shell::AppTab::home) {
      set_sim_scenario_failed("app tabs: a tap on '" + label + "' did not select its tab");
      return;
    }
    check_tab_layout(("app tab " + label).c_str());
    if (has_sim_failure()) return;
  }
}

}  // namespace sim
