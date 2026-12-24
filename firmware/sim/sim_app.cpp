// The real app on the demo sources (see sim_app.h).
#include "sim_app.h"

#include <memory>
#include <string>
#include <utility>

#include "app/app.h"
#include "app/find_label.h"
#include "app_shell/model/app_tabs.h"
#include "copy/copy.h"
#include "demo/demo_system_time.h"
#include "demo/demo_wifi_radio.h"
#include "local_time/model/stockholm_time.h"
#include "logbook/port/event_log.h"
#include "lvgl.h"
#include "network/service/network_store.h"
#include "sim_display.h"
#include "sim_main_loop.h"
#include "sim_memory_kv_store.h"
#include "sim_tab_check.h"

namespace sim {
namespace {

constexpr int32_t kSettleMs = 3'000;

struct AppRun {
  SimMemoryKvStore app, network, clock;
  logbook::NullEventLog event_log;
  std::unique_ptr<demo::DemoSystemTime> time;
  std::unique_ptr<demo::DemoWifiRadio> radio;
  std::unique_ptr<network::NetworkService> network_service;
  std::unique_ptr<local_time::ClockService> clock_service;
  std::vector<std::string> log;
};
std::unique_ptr<AppRun> app_run;
std::vector<std::string> last_log;  // kept after stop_sim_app, for a check that reads it

}  // namespace

void stop_sim_app() {
  app::stop_app();
  SimMainLoop::get().clear();
  app_run.reset();
}

void start_sim_app(const AppStart& start) {
  stop_sim_app();
  SimMainLoop& loop = SimMainLoop::get();
  loop.start();
  app_run = std::make_unique<AppRun>();
  AppRun& run = *app_run;
  if (start.has_saved_network) {
    network::NetworkStore store{run.network};
    (void)store.write_networks({{"Hemma", std::string(demo::kDemoWifiPassword)}});
  }
  const int64_t start_s = local_time::from_stockholm({2026, 12, 24}, 9 * 60 + 41, 0, 0);
  run.time = std::make_unique<demo::DemoSystemTime>(start_s, loop, loop, start.is_clock_set);
  run.radio = std::make_unique<demo::DemoWifiRadio>(loop);
  run.radio->set_router_down(!start.has_wifi);
  for (const network::AccessPoint& extra : start.extra_networks) run.radio->add_network(extra);
  run.network_service = std::make_unique<network::NetworkService>(*run.radio, run.network, loop);
  run.clock_service = std::make_unique<local_time::ClockService>(*run.time, loop, run.clock, *run.time);
  app::show_boot_screen();  // as app_main does once the panel is up
  if (start.stops_at_boot_screen) return;
  app::start_app({.network = *run.network_service,
                  .store = run.app,
                  .clock = *run.clock_service,
                  .event_log = run.event_log,
                  .start_mode = start.is_safe_start ? app::StartMode::safe : app::StartMode::normal,
                  .scheduler = loop,
                  .wall_clock = *run.time,
                  .restart = [] {},
                  .log = [](std::string_view line) {
                    if (app_run) app_run->log.emplace_back(line);
                  }});
  advance_sim_app(kSettleMs);
}

void advance_sim_app(int64_t ms) { SimMainLoop::get().advance_ms(ms); }

demo::DemoWifiRadio* get_sim_radio() { return app_run ? app_run->radio.get() : nullptr; }

const std::vector<std::string>& get_sim_app_log() { return app_run ? app_run->log : last_log; }

bool tap_sim_text(std::string_view text) {
  const auto centre = app::find_label_centre(text);
  if (!centre) {
    set_sim_scenario_failed("app: no visible text '" + std::string(text) + "' to tap");
    return false;
  }
  lv_point_t point = *centre;
  lv_obj_t* target = lv_indev_search_obj(lv_screen_active(), &point);
  while (target != nullptr && !lv_obj_has_flag(target, LV_OBJ_FLAG_CLICKABLE)) target = lv_obj_get_parent(target);
  if (target == nullptr) {
    set_sim_scenario_failed("app: nothing to tap under '" + std::string(text) + "'");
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
