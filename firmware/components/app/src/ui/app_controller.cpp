// AppController: setup, then the tab frame. See app_controller.h.
#include "app_controller.h"

#include <functional>
#include <string_view>
#include <utility>
#include <vector>

#include "app/model/start_plan.h"
#include "app/service/server_clock_link.h"
#include "app_shell/frame.h"
#include "boot_controller.h"
#include "boot_screen.h"
#include "copy/copy.h"
#include "copy/time_text.h"
#include "equipment_controller.h"
#include "ha_controller.h"
#include "home_controller.h"
#include "local_time/model/stockholm_time.h"
#include "app/ui/home_view_copy.h"
#include "reminder_takeover_layer.h"
#include "music_controller.h"
#include "rest_alarm_controller.h"
#include "routine_edit_controller.h"
#include "routines_controller.h"
#include "screen_settings_controller.h"
#include "server_controller.h"
#include "session_controller.h"
#include "settings/ui/settings_page.h"
#include "settings_controller.h"
#include "setup_controller.h"
#include "stats_controller.h"
#include "sync/ui/sync_status_text.h"
#include "trigger_settings_controller.h"
#include "ui_kit/version_text.h"
#include "wake_overlay.h"
#include "wifi_settings_controller.h"

namespace app::ui {
namespace {

constexpr uint32_t kClockTickMs = 60'000;
constexpr uint32_t kPullWaitMs = 250;  // how often a waiting redraw asks whether the pull has ended

shared::LinkState to_link_state(const network::WifiLink& link) {
  switch (link.status) {
    case network::WifiStatus::connected: return shared::LinkState::up;
    case network::WifiStatus::joining: return shared::LinkState::joining;
    default: return shared::LinkState::lost;
  }
}

const char* to_tab_name(app_shell::AppTab tab) {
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

AppController::AppController(const AppPorts& ports)
    : ports_(ports),
      ha_start_(ports_.home_assistant, ports_.sync, ports_.start_mode),
      ha_settings_({.training = ports_.training,
                    .scheduler = ports_.scheduler,
                    .record_time = ports_.record_time,
                    .display_store = ports_.display_store,
                    .set_watched = [&screen = ports_.screen](const display::HaChoices& choices) {
                      screen.set_watched(choices);
                    },
                    .set_media = ports_.set_media_entities,
                    .log = ports_.log}) {}

AppController::~AppController() {
  *alive_ = false;
  boot_.reset();
  setup_.reset();  // gives the network's callbacks back
  session_.reset();
  home_.reset();   // gives the store's callback back
  editor_.reset();
  routines_.reset();
  music_.reset();  // gives the media port's callback back
  settings_.reset();
  stats_.reset();
  equipment_.reset();
  wifi_.reset();  // gives the network's callbacks back
  server_.reset();
  ha_.reset();  // gives HaService's on_login_outcome back
  ports_.home_assistant.on_status_changed = {};
  ha_stats_watch_.reset();  // gives the sender's slots back
  reminder_takeover_.reset();
  takeover_layer_.reset();
  rest_alarm_watch_.reset();
  screen_settings_.reset();
  trigger_settings_.reset();
  rest_alarm_.reset();
  ports_.screen.on_backlight_changed = {};
  ports_.screen.log = {};
  wake_overlay_.reset();
  ports_.training.on_changed = {};
  ports_.training.on_own_records = {};
  ports_.sync.on_confirmed = {};
  ports_.sync.on_push_ended = {};
  ports_.sync.on_marks_written = {};
  if (ports_.changes != nullptr) {
    ports_.changes->on_live = {};
    ports_.changes->on_open_changed = {};
  }
  ports_.network.on_link_changed = {};
  ports_.clock.on_time_known = {};
  ports_.clock.on_clock_set = {};
  ports_.clock.log = {};
  ports_.sync.on_status_changed = {};
  unlink_server_clock(ports_.sync);
  if (ports_.changes != nullptr) unlink_changes_channel(*ports_.changes, ports_.sync);
  if (screen_ != nullptr) lv_obj_delete_async(screen_);
}

void AppController::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

void AppController::start() {
  if (should_start_wifi(ports_.start_mode)) {
    start_normal();
  } else {
    start_safe();
  }
}

void AppController::start_safe() {
  const StartPlan plan = make_start_plan({.is_safe_start = true});
  log("app: safe start");
  const std::function<void()> restart = ports_.restart;
  // The boot screen stays, in its safe state: START AGAIN restarts.
  boot_ = std::make_unique<BootController>(ports_, BootController::Hooks{});
  boot_->start_safe([restart] {
    if (restart) restart();
  });
  // Tries again after kSafeStartRetryMs (a tap on "Start again" restarts at once).
  if (plan.retry_after_ms > 0 && restart) {
    ports_.scheduler.post_delayed_job(static_cast<uint32_t>(plan.retry_after_ms), [alive = std::weak_ptr<bool>(alive_), restart] {
      if (!alive.expired()) restart();
    });
  }
}

void AppController::start_normal() {
  const std::weak_ptr<bool> alive = alive_;
  ports_.network.on_link_changed = [this, alive](const network::WifiLink& link) {
    if (!alive.expired()) apply_link(link);
  };
  ports_.clock.on_clock_set = [this, alive](local_time::ClockSetBy by) {
    if (alive.expired()) return;
    const std::string_view source = by == local_time::ClockSetBy::sntp             ? "sntp"
                                    : by == local_time::ClockSetBy::date_header    ? "date header"
                                    : by == local_time::ClockSetBy::workout_server ? "workout server"
                                                                                   : "system";
    ports_.event_log.note_clock_set(source);
    log("clock: synced (" + std::string(source) + ")");
  };
  ports_.clock.log = [this, alive](std::string_view line) {
    if (!alive.expired()) log(line);
  };
  ports_.clock.on_time_known = [this, alive] {
    if (alive.expired()) return;
    if (boot_) boot_->on_clock_known();
    refresh_clock();
  };
  // The Wi-Fi join happens on the boot screen (no joining page): BootController follows the link and the clock.
  BootController::Hooks hooks;
  hooks.on_exit = [this, alive](BootExit exit) {
    if (!alive.expired()) finish_boot(exit);
  };
  hooks.log = [this, alive](std::string_view line) {
    if (!alive.expired()) log(line);
  };
  boot_ = std::make_unique<BootController>(ports_, std::move(hooks));
  // From the start (the move's own write, a pull during the boot screen): the Home Assistant settings follow every
  // change; the tabs, once they are up. Posted: the write that changed the store may come from a widget's own event.
  ports_.training.on_changed = [this, alive] {
    if (alive.expired() || is_training_change_posted_) return;  // the waiting job reads this change too
    is_training_change_posted_ = true;
    post_training_change(0);
  };
  // Before the network: the link it reports goes on to sync.
  ports_.sync.on_status_changed = [this, alive] {
    if (!alive.expired()) apply_sync_status();
  };
  link_server_clock(ports_.sync, ports_.clock);
  // The live session state the screens show: the server's with this board's pending writes on top, else its own.
  shown_live_ = std::make_unique<ShownLiveState>(
      ShownLiveStatePorts{.get_db_id = [&sync = ports_.sync] { return sync.get_marks().db_id; },
                          .get_acked_seq = [&sync = ports_.sync] { return sync.get_marks().acked_seq; },
                          .is_paired = [&sync = ports_.sync] { return sync.get_channel_target().has_value(); },
                          .is_pushing = [&sync = ports_.sync] { return sync.is_pushing(); },
                          .post_delayed =
                              [&scheduler = ports_.scheduler](uint32_t delay_ms, std::function<void()> job) {
                                scheduler.post_delayed_job(delay_ms, std::move(job));
                              }});
  // Its own job, never waiting for a pull (the server sends `changes`, then `live`: a pull is usually running): the
  // screens that show the live state redraw at once.
  shown_live_->on_changed = [this, alive] {
    if (alive.expired() || is_live_change_posted_) return;
    is_live_change_posted_ = true;
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      is_live_change_posted_ = false;
      apply_live_change();
    });
  };
  ports_.training.on_own_records = [this, alive](const std::vector<journal::Record>& written) {
    if (!alive.expired()) shown_live_->on_own_records(written);
  };
  ports_.sync.on_confirmed = [this, alive](int64_t change_no, bool is_outbox_empty) {
    if (!alive.expired()) shown_live_->on_confirmed(change_no, is_outbox_empty);
  };
  ports_.sync.on_push_ended = [this, alive] {
    if (!alive.expired()) shown_live_->on_push_ended();
  };
  ports_.sync.on_marks_written = [this, alive] {
    if (!alive.expired()) shown_live_->on_marks_written();
  };
  ports_.sync.start();
  if (ports_.changes != nullptr) {
    ports_.changes->on_live = [this, alive](session::LiveState live) {
      if (!alive.expired()) shown_live_->on_live(std::move(live));
    };
    ports_.changes->on_open_changed = [this, alive](bool is_open) {
      if (!alive.expired()) shown_live_->on_channel(is_open);
    };
    // Pairing lost or changed: the old server's state goes at once (the channel's teardown says closed too).
    link_changes_channel(*ports_.changes, ports_.sync, [this, alive](bool) {
      if (!alive.expired()) shown_live_->on_unpaired();
    });
    ports_.changes->log = [this, alive](std::string_view line) {
      if (!alive.expired()) log(line);
    };
    ports_.changes->start();  // it connects at link up, while paired
  }
  ports_.home_assistant.on_status_changed = [this, alive](home_assistant::HaStatus) {
    if (!alive.expired()) apply_ha_status();
  };
  ha_start_.start();  // the stored session and sync's address; it connects at the first link up
  ports_.clock.start();
  // After the clock has loaded the last date (the move's save is the first record time; see record_time_source.h),
  // before the network: the record's choices and player handed on; plan 6b's choices moved into it once.
  ha_settings_.start();
  ports_.network.start();
  boot_->start(ports_.network.has_credentials());
}

// The boot screen's sequence ended: HOME (a saved network, joined or not), or the Wi-Fi list (none saved).
void AppController::finish_boot(BootExit exit) {
  if (!boot_) return;
  boot_.reset();
  if (exit == BootExit::setup) {
    start_setup();
  } else {
    open_home();
  }
}

void AppController::start_setup() {
  const std::weak_ptr<bool> alive = alive_;
  SetupController::Hooks hooks;
  hooks.adopt_screen = [this, alive] {
    if (!alive.expired()) adopt_screen();
  };
  hooks.on_done = [this, alive] {
    // Not inside the setup controller's own callback: it is freed from the main loop.
    ports_.scheduler.post_job([this, alive] {
      if (!alive.expired()) open_home();
    });
  };
  hooks.log = [this, alive](std::string_view line) {
    if (!alive.expired()) log(line);
  };
  setup_ = std::make_unique<SetupController>(ports_.network, ports_.clock, ports_.scheduler, std::move(hooks));
  setup_->start();
}

void AppController::open_home() {
  if (home_) return;
  setup_.reset();
  boot_.reset();
  log("app: home");
  start_screen();
  start_ha_stats();
  start_rest_alarm_watch();
  const std::weak_ptr<bool> alive = alive_;
  home_ = std::make_unique<HomeController>(
      ports_, HomeController::Hooks{.on_pill_changed =
                                        [this, alive] {
                                          if (!alive.expired()) refresh_frame();
                                        },
                                    .open_session =
                                        [this, alive](const std::optional<journal::RecordId>& routine_id,
                                                      int32_t variant_index) {
                                          if (!alive.expired()) open_session(routine_id, variant_index);
                                        },
                                    .get_live = [this](const history::TrainingState& state, int64_t now_ms) {
                                      return shown_live_->get(state, now_ms);
                                    }});
  routines_ = std::make_unique<RoutinesController>(
      ports_, RoutinesController::Hooks{.open_editor =
                                            [this, alive](const journal::RecordId& routine_id) {
                                              if (!alive.expired()) open_routine(routine_id);
                                            },
                                        .open_new =
                                            [this, alive] {
                                              if (!alive.expired()) open_routine(std::nullopt);
                                            }});
  settings_ = std::make_unique<SettingsController>(
      ports_, ha_settings_, SettingsController::Hooks{.rebuild =
                                                          [this, alive] {
                                                            if (!alive.expired()) show_tab(tab_);
                                                          },
                                                      .on_page =
                                                          [this, alive](lv_obj_t* status_bar) {
                                                            if (alive.expired()) return;
                                                            adopt_screen();  // the frame goes, or the page before
                                                            page_bar_ = status_bar;
                                                            set_page_status();
                                                          },
                                                      .on_close =
                                                          [this, alive] {
                                                            if (!alive.expired()) close_to_settings();
                                                          },
                                                      .open_about =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_about();
                                                          },
                                                      .open_plates =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_equipment(false);
                                                          },
                                                      .open_handles =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_equipment(true);
                                                          },
                                                      .open_wifi =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_wifi();
                                                          },
                                                      .open_server =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_server();
                                                          },
                                                      .open_home_assistant =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_home_assistant();
                                                          },
                                                      .open_screen_page =
                                                          [this, alive](display::ui::ScreenPage page) {
                                                            if (!alive.expired()) open_screen_page(page);
                                                          },
                                                      .open_trigger_buttons =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_trigger_buttons();
                                                          },
                                                      .open_rest_alarm =
                                                          [this, alive] {
                                                            if (!alive.expired()) open_rest_alarm();
                                                          }});
  music_ = std::make_unique<MusicController>(ports_, ha_settings_);
  stats_ = std::make_unique<StatsController>(ports_);
  show_tab(app_shell::AppTab::home);
  post_clock_tick();
  start_reminder_takeover();  // over HOME
}

void AppController::open_session(const std::optional<journal::RecordId>& routine_id, int32_t variant_index) {
  const std::weak_ptr<bool> alive = alive_;
  SessionController::Hooks hooks;
  hooks.on_home = [this, alive] {
    if (!alive.expired()) close_session();
  };
  hooks.on_hold_off = [this, alive](int64_t until_uptime_ms) {
    if (!alive.expired()) hold_off_until_ms_ = until_uptime_ms;
  };
  hooks.get_live = [this](const history::TrainingState& state, int64_t now_ms) {
    return shown_live_->get(state, now_ms);
  };
  auto session = std::make_unique<SessionController>(ports_, ha_settings_, routine_id, variant_index,
                                                     hold_off_until_ms_, std::move(hooks));
  // The session screen takes the media port's callback: MUSIC, when the pill is tapped there, gives it back first.
  music_->release();
  if (!session->open()) return music_->resume();
  session_ = std::move(session);
  adopt_screen();  // the frame goes, and HOME with it
  if (reminder_takeover_) reminder_takeover_->refresh();  // waits while the session screen is up
}

void AppController::close_session() {
  session_.reset();
  show_tab(app_shell::AppTab::home);
  if (reminder_takeover_) reminder_takeover_->refresh();  // one that waited for the session comes now
}

void AppController::open_about() {
  const std::weak_ptr<bool> alive = alive_;
  const ui_kit::Page page = settings::ui::open_about(ui_kit::get_version_text(), [this, alive] {
    if (alive.expired()) return;
    // Not inside the back button's own event: it goes with its screen.
    ports_.scheduler.post_job([this, alive] {
      if (!alive.expired()) close_to_settings();
    });
  });
  adopt_screen();  // the frame goes
  page_bar_ = lv_obj_get_child(page.screen, 0);
  set_page_status();
}

void AppController::open_equipment(bool is_handles) {
  const std::weak_ptr<bool> alive = alive_;
  EquipmentController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  equipment_ = std::make_unique<EquipmentController>(ports_, std::move(hooks));
  if (is_handles) {
    equipment_->open_handles();
  } else {
    equipment_->open_plates();
  }
}

void AppController::open_wifi() {
  const std::weak_ptr<bool> alive = alive_;
  WifiSettingsController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the screen before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  hooks.log = [this, alive](std::string_view line) {
    if (!alive.expired()) log(line);
  };
  wifi_ = std::make_unique<WifiSettingsController>(ports_, std::move(hooks));
  wifi_->open();
}

void AppController::open_server() {
  const std::weak_ptr<bool> alive = alive_;
  ServerController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  // An unpaired device's new address changes no sync status: Home Assistant's allowlist is told here.
  hooks.on_address_saved = [this, alive] {
    if (!alive.expired()) ha_start_.refresh_server_address();
  };
  server_ = std::make_unique<ServerController>(ports_, std::move(hooks));
  server_->open();
}

void AppController::open_home_assistant() {
  const std::weak_ptr<bool> alive = alive_;
  HaController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  ha_ = std::make_unique<HaController>(ports_, std::move(hooks));
  ha_->open();
}

// The screen's rules from the first HOME on (the boot screen and the first-run setup stay lit): the wake overlay
// follows the backlight, and a touch on it only wakes the screen.
void AppController::start_screen() {
  const std::weak_ptr<bool> alive = alive_;
  wake_overlay_ = std::make_unique<WakeOverlay>([this, alive] {
    // Not inside the overlay's own event: the wake deletes it.
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      log("screen: woken by a touch");
      ports_.screen.start_wake();
    });
  });
  ports_.screen.log = [this, alive](std::string_view line) {
    if (!alive.expired()) log(line);
  };
  ports_.screen.on_backlight_changed = [this, alive](bool is_on) {
    if (!alive.expired() && wake_overlay_) wake_overlay_->set_backlight_on(is_on);
  };
  // LVGL counts the time without a touch from the display's start: the boot and a Wi-Fi join take more than a short
  // Screen off after, so HOME would show dark. HOME showing counts as the last touch.
  lv_display_trigger_activity(nullptr);
  ports_.screen.start();
}

// The stats sensors to Home Assistant, from the first HOME on.
void AppController::start_ha_stats() {
  if (ports_.ha_stats == nullptr || ha_stats_watch_) return;
  const std::weak_ptr<bool> alive = alive_;
  ha_stats_watch_ = std::make_unique<HaStatsWatch>(
      HaStatsWatchPorts{.get_state = [&training = ports_.training]() -> const history::TrainingState& {
                          return training.get_state();
                        },
                        .scheduler = ports_.scheduler,
                        .record_time = ports_.record_time,
                        .on_stats_refused =
                            [this, alive] {
                              if (!alive.expired() && ha_) ha_->refresh();
                            },
                        .log = ports_.log},
      *ports_.ha_stats);
  ha_stats_watch_->start();
}

// The reminder takeover, from the first HOME on: the screen's rules (the sleep hours, presence) run by then. Its layer
// lies on LVGL's top layer, over whatever screen the app shows.
void AppController::start_reminder_takeover() {
  if (ports_.reminder_store == nullptr || reminder_takeover_) return;
  const std::weak_ptr<bool> alive = alive_;
  takeover_layer_ = std::make_unique<ReminderTakeoverLayer>(ports_.scheduler, [this, alive] {
    if (!alive.expired() && reminder_takeover_) reminder_takeover_->dismiss();
  });
  reminder_takeover_ = std::make_unique<ReminderTakeover>(ReminderTakeoverPorts{
      .get_state = [&training = ports_.training]() -> const history::TrainingState& { return training.get_state(); },
      .scheduler = ports_.scheduler,
      .record_time = ports_.record_time,
      .screen = ports_.screen,
      .store = *ports_.reminder_store,
      .is_vacant = [&screen = ports_.screen] { return screen.get_presence() == display::Presence::vacant; },
      .is_session_screen_up = [this] { return session_ != nullptr; },
      .show = [this](const reminder::ReminderView& view) { takeover_layer_->show(make_takeover_view(view)); },
      .hide = [this] { takeover_layer_->hide(); },
      .log = ports_.log});
  reminder_takeover_->start();
}

// The rest's end, whatever screen shows (ruling R56), from the first HOME: the screen's rules run by then.
void AppController::start_rest_alarm_watch() {
  if (ports_.start_mode == StartMode::safe || rest_alarm_watch_) return;
  rest_alarm_watch_ = std::make_unique<RestAlarmWatch>(
      RestAlarmWatchPorts{.get_state = [&training = ports_.training]() -> const history::TrainingState& {
                            return training.get_state();
                          },
                          .get_live = [this, &training = ports_.training](int64_t now_ms) {
                            return shown_live_->get(training.get_state(), now_ms);
                          },
                          .scheduler = ports_.scheduler,
                          .record_time = ports_.record_time,
                          .screen = ports_.screen,
                          .sender = ports_.rest_alarm,
                          .log = ports_.log});
  rest_alarm_watch_->refresh();
}

void AppController::open_screen_page(display::ui::ScreenPage page) {
  const std::weak_ptr<bool> alive = alive_;
  ScreenSettingsController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  // The picker's LOG IN: the Home Assistant page in place of the screen pages (posted: this hook goes with them).
  hooks.open_home_assistant = [this, alive] {
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      screen_settings_.reset();
      open_home_assistant();
    });
  };
  screen_settings_ = std::make_unique<ScreenSettingsController>(ports_, ha_settings_, std::move(hooks));
  screen_settings_->open(page);
}

void AppController::open_trigger_buttons() {
  const std::weak_ptr<bool> alive = alive_;
  TriggerSettingsController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  // LOG IN: the Home Assistant page in place of the trigger pages (posted: this hook goes with them).
  hooks.open_home_assistant = [this, alive] {
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      trigger_settings_.reset();
      open_home_assistant();
    });
  };
  trigger_settings_ = std::make_unique<TriggerSettingsController>(ports_, ha_settings_, std::move(hooks));
  trigger_settings_->open();
}

void AppController::open_rest_alarm() {
  const std::weak_ptr<bool> alive = alive_;
  RestAlarmController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_settings();
  };
  // LOG IN: the Home Assistant page in place of this one (posted: this hook goes with it).
  hooks.open_home_assistant = [this, alive] {
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      rest_alarm_.reset();
      open_home_assistant();
    });
  };
  // PAIR WITH SERVER: the Server page in place of this one (posted, as LOG IN).
  hooks.open_server = [this, alive] {
    ports_.scheduler.post_job([this, alive] {
      if (alive.expired()) return;
      rest_alarm_.reset();
      open_server();
    });
  };
  rest_alarm_ = std::make_unique<RestAlarmController>(ports_, ha_settings_, std::move(hooks));
  rest_alarm_->open();
}

void AppController::open_routine(std::optional<journal::RecordId> routine_id) {
  const std::weak_ptr<bool> alive = alive_;
  RoutineEditController::Hooks hooks;
  hooks.on_page = [this, alive](lv_obj_t* status_bar) {
    if (alive.expired()) return;
    adopt_screen();  // the frame goes, or the page before
    page_bar_ = status_bar;
    set_page_status();
  };
  hooks.on_close = [this, alive] {
    if (!alive.expired()) close_to_routines();
  };
  editor_ = std::make_unique<RoutineEditController>(ports_, std::move(hooks));
  if (routine_id) {
    editor_->open(*routine_id);
  } else {
    editor_->open_new();
  }
}

void AppController::close_to_routines() {
  if (page_bar_ == nullptr) return;  // a second tap on back
  editor_.reset();
  show_tab(app_shell::AppTab::routines);
  routines_->restore_scroll();
}

void AppController::close_to_settings() {
  if (page_bar_ == nullptr) return;  // a second tap on back
  equipment_.reset();
  wifi_.reset();
  server_.reset();
  ha_.reset();
  screen_settings_.reset();
  trigger_settings_.reset();
  rest_alarm_.reset();
  // A page a group opened goes back to that group (GLOSSARY "Settings group"), where it was scrolled.
  if (settings_->get_group() != settings::ui::SettingsGroup::top) {
    settings_->reopen_group();
    return;
  }
  show_tab(app_shell::AppTab::settings);
  settings_->restore_scroll();
}

void AppController::set_page_status() {
  if (page_bar_ == nullptr) return;
  ui_kit::set_status_clock(page_bar_, get_clock_text());
  ui_kit::set_status_word(page_bar_, get_status_word());
}

std::string AppController::get_status_word() const { return server_sync::make_status_word(ports_.sync.get_status()); }

// The bar on show: a page's, or the frame's.
void AppController::refresh_status_bar() {
  set_page_status();
  refresh_frame();
}

// The status word, and what names the sync state.
void AppController::apply_sync_status() {
  refresh_status_bar();
  if (settings_) settings_->refresh();
  if (server_) server_->refresh();
}

void AppController::apply_ha_status() {
  if (settings_) settings_->refresh();
  if (ha_) ha_->refresh();
  if (screen_settings_) screen_settings_->refresh();
  if (ports_.on_ha_status) ports_.on_ha_status(ports_.home_assistant.get_status());
  // After the media source heard of it: MUSIC and the media bar say why there is no player, the buttons dim.
  if (trigger_settings_) trigger_settings_->refresh();
  if (rest_alarm_) rest_alarm_->refresh();
  if (music_) music_->refresh();
  if (session_) session_->refresh_media();
}

// A pull appends chunk by chunk: the tabs are read again once, when it has ended. A tab opened meanwhile is built
// from the store as it is then.
void AppController::post_training_change(uint32_t delay_ms) {
  ports_.scheduler.post_delayed_job(delay_ms, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    if (ports_.sync.is_pulling()) {
      post_training_change(kPullWaitMs);
      return;
    }
    is_training_change_posted_ = false;
    apply_training_change();
  });
}

// A live message, a confirm, a teardown: what shows the live state, also during a pull (its records are read as they
// are; the pull's end redraws everything again).
void AppController::apply_live_change() {
  if (rest_alarm_watch_) rest_alarm_watch_->refresh();
  if (home_) home_->refresh();
  if (session_) session_->refresh();
}

void AppController::apply_training_change() {
  ha_settings_.refresh();
  if (ha_stats_watch_) ha_stats_watch_->refresh();  // the stats
  if (reminder_takeover_) reminder_takeover_->refresh();  // a set logged here or on the web closes it
  // A set logged or undone, +1 MIN's session version, a pulled one (a `rest` from the web): the running rest's end.
  if (rest_alarm_watch_) rest_alarm_watch_->refresh();
  if (screen_settings_) screen_settings_->refresh_choices();  // a pulled ha_settings on an open light follow page
  if (settings_) settings_->refresh();
  if (home_) home_->refresh();
  if (routines_) routines_->refresh();
  if (stats_) stats_->update_data();
  if (trigger_settings_) trigger_settings_->refresh();
  if (rest_alarm_) rest_alarm_->refresh();
  if (music_) music_->refresh();  // the TRIGGERS row, the chosen player
  if (session_) session_->refresh();
}

app_shell::FrameView AppController::make_frame_view() {
  app_shell::FrameView view;
  view.clock_text = get_clock_text();
  view.status_word = get_status_word();
  view.selected_tab = tab_;
  const std::weak_ptr<bool> alive = alive_;
  view.on_tab = [this, alive](app_shell::AppTab picked) {
    if (alive.expired() || picked == tab_) return;
    log(std::string("app: tab ") + to_tab_name(picked));
    show_tab(picked);
  };
  if (home_) view.running_text = home_->get_pill_text();
  // A session with nothing to show (its routine gone and no exercise it logged left) shows its words, takes no tap.
  if (home_ && home_->can_open_pill()) {
    view.on_running = [this, alive] {
      if (!alive.expired() && home_) home_->open_running_session();
    };
  }
  return view;
}

void AppController::show_tab(app_shell::AppTab tab) {
  tab_ = tab;
  content_ = nullptr;
  page_bar_ = nullptr;
  home_->show(nullptr);  // the old content goes with its screen; the pill's words are read for the new frame
  routines_->show(nullptr);
  settings_->show(nullptr);
  music_->show(nullptr);
  stats_->show(nullptr);
  content_ = app_shell::make_frame(make_frame_view());
  if (tab == app_shell::AppTab::home) home_->show(content_);
  if (tab == app_shell::AppTab::routines) routines_->show(content_);
  if (tab == app_shell::AppTab::settings) settings_->show(content_);
  if (tab == app_shell::AppTab::music) music_->show(content_);
  if (tab == app_shell::AppTab::stats) stats_->show(content_);
  lv_screen_load(lv_obj_get_screen(content_));
  adopt_screen();
}

void AppController::adopt_screen() {
  lv_obj_t* active = lv_screen_active();
  release_boot_screen();  // the first screen the app loads replaces the boot screen
  if (active == screen_) return;
  if (settings_) settings_->adopt_screen(active);
  lv_obj_t* old = std::exchange(screen_, active);
  if (old != nullptr) lv_obj_delete_async(old);
  if (lv_obj_get_screen(content_ != nullptr ? content_ : active) != active) {
    content_ = nullptr;
    if (home_) home_->show(nullptr);
    if (routines_) routines_->show(nullptr);
    if (settings_) settings_->show(nullptr);
    if (music_) music_->show(nullptr);
    if (stats_) stats_->show(nullptr);
  }
}

void AppController::apply_link(const network::WifiLink& link) {
  const shared::LinkState state = to_link_state(link);
  log(std::string("link: ") + (state == shared::LinkState::up ? "up" : state == shared::LinkState::joining ? "joining" : "lost"));
  ports_.event_log.note_link(state);
  ports_.clock.set_link_up(state == shared::LinkState::up);
  ports_.sync.set_link_up(state == shared::LinkState::up);
  if (ports_.changes != nullptr) ports_.changes->set_link_up(state == shared::LinkState::up);
  ha_start_.set_link_up(state == shared::LinkState::up);
  if (boot_) boot_->on_link_changed(link);
  if (settings_) settings_->refresh();  // the Wi-Fi row names the joined network
}

std::string AppController::get_clock_text() const {
  if (!ports_.clock.is_known()) return {};
  return copy::to_clock_text(local_time::to_stockholm(ports_.wall_clock.get_unix_s()).minute_of_day);
}

// The status bar in place when the frame is up; a frame built without it is built again.
void AppController::refresh_frame() {
  if (content_ == nullptr || setup_ || boot_) return;
  if (!app_shell::update_frame(content_, make_frame_view())) show_tab(tab_);
}

// The clock is set or a minute on: the clock line, and what HOME reads from the time.
void AppController::refresh_clock() {
  refresh_status_bar();
  if (content_ == nullptr || setup_ || boot_) return;
  if (home_) home_->refresh();
  if (routines_) routines_->refresh();
  if (stats_) stats_->refresh();
}

// Each minute, at the minute: the clock line changes.
void AppController::post_clock_tick() {
  const int64_t second = ports_.wall_clock.get_unix_s() % 60;
  const uint32_t wait_ms = ports_.clock.is_known() ? static_cast<uint32_t>((60 - second) * 1000) : kClockTickMs;
  ports_.scheduler.post_delayed_job(wait_ms, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    refresh_clock();
    post_clock_tick();
  });
}

}  // namespace app::ui
