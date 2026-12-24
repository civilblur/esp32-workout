// AppController: setup, then the tab frame. See app_controller.h.
#include "app_controller.h"

#include <utility>

#include "app/model/start_plan.h"
#include "app_shell/frame.h"
#include "boot_controller.h"
#include "boot_screen.h"
#include "copy/time_text.h"
#include "home_controller.h"
#include "local_time/model/stockholm_time.h"
#include "session_controller.h"
#include "setup_controller.h"

namespace app::ui {
namespace {

constexpr uint32_t kClockTickMs = 60'000;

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

AppController::AppController(const AppPorts& ports) : ports_(ports) {}

AppController::~AppController() {
  *alive_ = false;
  boot_.reset();
  setup_.reset();  // gives the network's callbacks back
  session_.reset();
  home_.reset();   // gives the store's callback back
  ports_.network.on_link_changed = {};
  ports_.clock.on_time_known = {};
  ports_.clock.on_clock_set = {};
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
    const std::string_view source = by == local_time::ClockSetBy::sntp          ? "sntp"
                                    : by == local_time::ClockSetBy::date_header ? "date header"
                                                                                : "system";
    ports_.event_log.note_clock_set(source);
    log("clock: synced (" + std::string(source) + ")");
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
  ports_.clock.start();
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
  const std::weak_ptr<bool> alive = alive_;
  home_ = std::make_unique<HomeController>(
      ports_, HomeController::Hooks{.on_pill_changed =
                                        [this, alive] {
                                          if (!alive.expired()) refresh_frame();
                                        },
                                    .open_session =
                                        [this, alive](const journal::RecordId& routine_id, int32_t variant_index) {
                                          if (!alive.expired()) open_session(routine_id, variant_index);
                                        }});
  show_tab(app_shell::AppTab::home);
  post_clock_tick();
}

void AppController::open_session(const journal::RecordId& routine_id, int32_t variant_index) {
  const std::weak_ptr<bool> alive = alive_;
  auto session = std::make_unique<SessionController>(ports_, routine_id, variant_index,
                                                     SessionController::Hooks{.on_home = [this, alive] {
                                                       if (!alive.expired()) close_session();
                                                     }});
  if (!session->open()) return;
  session_ = std::move(session);
  adopt_screen();  // the frame goes, and HOME with it
}

void AppController::close_session() {
  session_.reset();
  show_tab(app_shell::AppTab::home);
}

app_shell::FrameView AppController::make_frame_view() {
  app_shell::FrameView view;
  view.clock_text = get_clock_text();
  view.selected_tab = tab_;
  const std::weak_ptr<bool> alive = alive_;
  view.on_tab = [this, alive](app_shell::AppTab picked) {
    if (alive.expired() || picked == tab_) return;
    log(std::string("app: tab ") + to_tab_name(picked));
    show_tab(picked);
  };
  if (home_) view.running_text = home_->get_pill_text();
  view.on_running = [this, alive] {
    if (!alive.expired() && home_) home_->open_running_session();
  };
  return view;
}

void AppController::show_tab(app_shell::AppTab tab) {
  tab_ = tab;
  content_ = nullptr;
  home_->show(nullptr);  // the old content goes with its screen; the pill's words are read for the new frame
  content_ = app_shell::make_frame(make_frame_view());
  // The other tabs' content areas are empty: their screens come with their features.
  if (tab == app_shell::AppTab::home) home_->show(content_);
  lv_screen_load(lv_obj_get_screen(content_));
  adopt_screen();
}

void AppController::adopt_screen() {
  lv_obj_t* active = lv_screen_active();
  release_boot_screen();  // the first screen the app loads replaces the boot screen
  if (active == screen_) return;
  lv_obj_t* old = std::exchange(screen_, active);
  if (old != nullptr) lv_obj_delete_async(old);
  if (lv_obj_get_screen(content_ != nullptr ? content_ : active) != active) {
    content_ = nullptr;
    if (home_) home_->show(nullptr);
  }
}

void AppController::apply_link(const network::WifiLink& link) {
  const shared::LinkState state = to_link_state(link);
  log(std::string("link: ") + (state == shared::LinkState::up ? "up" : state == shared::LinkState::joining ? "joining" : "lost"));
  ports_.event_log.note_link(state);
  ports_.clock.set_link_up(state == shared::LinkState::up);
  if (boot_) boot_->on_link_changed(link);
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
  if (content_ == nullptr || setup_ || boot_) return;
  refresh_frame();
  if (home_) home_->refresh();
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
