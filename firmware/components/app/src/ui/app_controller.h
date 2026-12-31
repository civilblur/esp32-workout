#pragma once
// The running app (internal to the app slice): the boot screen's sequence (BootController: the Wi-Fi join, the clock,
// the verdict), then the first-run setup when no network is saved, until its flow is done, then the five-tab frame with
// HOME selected (HomeController fills it; each tab's controller fills its content); a tap on a tab selects it. The
// session screen (SessionController) takes the frame's place until ‹ HOME. In a safe start: the boot screen's safe
// state and nothing else (no Wi-Fi, no setup). Everything runs on the main loop (the LVGL lock held on the device).
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/app.h"
#include "app/model/boot_sequence.h"
#include "app/service/ha_stats_watch.h"
#include "app/service/ha_settings_controller.h"
#include "app/service/ha_start.h"
#include "app/service/reminder_takeover.h"
#include "app/service/rest_alarm_watch.h"
#include "app/service/shown_live_state.h"
#include "app_shell/frame.h"
#include "display/ui/screen_views.h"
#include "lvgl.h"

namespace app::ui {

class BootController;
class EquipmentController;
class HaController;
class HomeController;
class MusicController;
class RoutineEditController;
class RoutinesController;
class ScreenSettingsController;
class ServerController;
class SessionController;
class SettingsController;
class StatsController;
class SetupController;
class TriggerSettingsController;
class RestAlarmController;
class ReminderTakeoverLayer;
class WakeOverlay;
class WifiSettingsController;

class AppController {
 public:
  explicit AppController(const AppPorts& ports);
  ~AppController();
  AppController(const AppController&) = delete;
  AppController& operator=(const AppController&) = delete;

  void start();

 private:
  void start_safe();
  void start_normal();
  void finish_boot(BootExit exit);
  void start_setup();
  void open_home();
  void show_tab(app_shell::AppTab tab);
  void open_session(const std::optional<journal::RecordId>& routine_id, int32_t variant_index);
  void close_session();  // back to HOME; the session keeps running
  void open_about();     // the About page, over the SETTINGS tab
  void open_equipment(bool is_handles);  // Weight plates or Handles, over the SETTINGS tab
  void open_wifi();                      // the Wi-Fi page, over the SETTINGS tab
  void open_server();                    // the Server page, over the SETTINGS tab
  void open_home_assistant();            // the Home Assistant page, over the SETTINGS tab
  void open_screen_page(display::ui::ScreenPage page);  // Brightness, Auto-dim, Sleep or Presence sensor
  void open_trigger_buttons();           // the trigger buttons page, over the SETTINGS tab
  void open_rest_alarm();                // the Rest alarm on Home Assistant page, over the SETTINGS tab
  void start_screen();                   // the screen's rules and the wake overlay, at the first HOME
  void start_ha_stats();                 // the stats sensors to Home Assistant, at the first HOME
  void start_reminder_takeover();        // the reminder and heads-up over the whole screen, at the first HOME
  void start_rest_alarm_watch();         // the rest's end, whatever screen shows, from the first HOME
  void open_routine(std::optional<journal::RecordId> routine_id);  // the editor, over ROUTINES; none: a new one
  void close_to_routines();
  void close_to_settings();  // from a page over the tab, back to where the list was
  void set_page_status();    // the status bar of a page over the tab
  void refresh_status_bar();  // the status bar on show: the clock and the status word, in place
  void adopt_screen();  // the screen just loaded is the app's; the one it replaces is freed
  void apply_link(const network::WifiLink& link);
  void apply_sync_status();
  void apply_ha_status();  // the Settings row and the Home Assistant page follow, then AppPorts::on_ha_status
  // The store changed: one job at a time reads it again, after the pull when one is coming in.
  void post_training_change(uint32_t delay_ms);
  void apply_training_change();  // SETTINGS, HOME, ROUTINES and STATS read the store again
  void apply_live_change();      // the rest alarm, HOME and the session screen read the shown live state again
  app_shell::FrameView make_frame_view();
  void refresh_clock();
  void refresh_frame();  // the status bar, in place
  void post_clock_tick();
  std::string get_clock_text() const;
  std::string get_status_word() const;  // sync's (GLOSSARY "Status word")
  void log(std::string_view line) const;

  AppPorts ports_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  HaStart ha_start_;  // Home Assistant: started at the first link up, never in a safe start
  // The ha_settings and trigger records behind the pages; started in a normal start (the choices and the player handed
  // on, the move of plan 6b's choices), told of every store change after.
  HaSettingsController ha_settings_;
  // The stats sensors to Home Assistant, from the first HOME (AppPorts::ha_stats; none without one).
  std::unique_ptr<HaStatsWatch> ha_stats_watch_;
  // The reminder takeover, from the first HOME (AppPorts::reminder_store; none without one), and its layer.
  std::unique_ptr<ReminderTakeover> reminder_takeover_;
  std::unique_ptr<ReminderTakeoverLayer> takeover_layer_;
  std::unique_ptr<RestAlarmWatch> rest_alarm_watch_;
  // What the screens show of the live session state (spec "Devices"); from the start, fed by the changes channel, the
  // sync's confirmations and the store's own writes.
  std::unique_ptr<ShownLiveState> shown_live_;
  std::unique_ptr<BootController> boot_;  // while the boot screen runs its sequence
  std::unique_ptr<SetupController> setup_;
  std::unique_ptr<HomeController> home_;  // once the frame is up
  std::unique_ptr<SessionController> session_;  // while its screen is up
  bool is_training_change_posted_ = false;
  bool is_live_change_posted_ = false;
  int64_t hold_off_until_ms_ = 0;  // uptime; LOG's hold-off outlives the session screen
  std::unique_ptr<RoutinesController> routines_;  // once the frame is up
  std::unique_ptr<RoutineEditController> editor_;  // while the routine editor is up
  std::unique_ptr<SettingsController> settings_;  // once the frame is up
  std::unique_ptr<StatsController> stats_;        // once the frame is up
  std::unique_ptr<EquipmentController> equipment_;  // while one of its pages is up
  std::unique_ptr<WifiSettingsController> wifi_;    // while the Wi-Fi page or its join screens are up
  std::unique_ptr<ServerController> server_;        // while the Server page or a page behind it is up
  std::unique_ptr<HaController> ha_;                // while the Home Assistant page or a typing page is up
  // While Brightness (or the light follow page behind it), Auto-dim, Sleep or Presence sensor is up.
  std::unique_ptr<ScreenSettingsController> screen_settings_;
  // While the trigger buttons page, a button's page or its keyboard page is up.
  std::unique_ptr<TriggerSettingsController> trigger_settings_;
  std::unique_ptr<RestAlarmController> rest_alarm_;
  std::unique_ptr<WakeOverlay> wake_overlay_;       // from the first HOME on
  std::unique_ptr<MusicController> music_;          // once the frame is up
  lv_obj_t* page_bar_ = nullptr;  // the status bar of a page over a tab (About, equipment, Wi-Fi, routine)
  lv_obj_t* screen_ = nullptr;   // the screen the app owns now
  lv_obj_t* content_ = nullptr;  // the frame's content area while a tab shows (else nullptr)
  app_shell::AppTab tab_ = app_shell::AppTab::home;
};

}  // namespace app::ui
