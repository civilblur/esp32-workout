// The first-run setup as the real app runs it (app::start_app on the demo radio; the screens are the setup slice's):
//   setup            nothing saved: the Wi-Fi list with the demo's three networks (Hemma, Grannen, Kontoret)
//   setup.password   "Hemma" tapped: the password page (a locked network), the keyboard up
//   setup.unusable   nothing saved, the router down, the open network "Grannen" tapped: the page "Can't join Grannen"
//                    (the join failure) with its way back to the list
//   setup.offline    "Hemma" saved but the router down: the join runs out its 20 s and HOME shows (the frame's tabs);
//                    the network keeps retrying in the background, the list never shows
// Walk (tools/sim.sh walk setup.join; shots in build/sim-walks/setup.join/): the finger taps "Hemma", types the
// password and taps Join: the setup ends and the frame shows (HOME).
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/setup_flow.h"
#include "copy/copy.h"
#include "demo/demo_wifi_radio.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_walk_steps.h"

namespace sim {
namespace {

using copy::CopyId;

std::string word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

bool expect_text(const std::string& text, const char* what) {
  if (app::find_label_centre(text)) return true;
  set_sim_scenario_failed(std::string("setup: ") + what + ": no visible text '" + text + "'");
  return false;
}

void open_list() {
  start_sim_app({.has_saved_network = false});
  advance_sim_app(3'000);  // the demo radio's scan answers
  if (!expect_text(word(CopyId::wifi_choose), "the list's header") || !expect_text("Hemma", "the list") ||
      !expect_text("Grannen", "the list") || !expect_text("Kontoret", "the list")) {
    return;
  }
  check_page_layout("setup list layout");
}

void open_password() {
  open_list();
  if (has_sim_failure() || !tap_sim_text("Hemma")) return;
  advance_sim_app(500);
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text("Hemma", "the password page's title") || !expect_text(word(CopyId::join), "the password page")) return;
  check_page_layout("setup password layout");
  // The SHOW toggle (copy "Show", drawn SHOW) turns into HIDE once tapped.
  if (!tap_sim_text(word(CopyId::show_password))) return;
  advance_sim_app(300);
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text(word(CopyId::hide_password), "the toggle after a tap")) return;
  if (app::find_label_centre(word(CopyId::show_password))) {
    set_sim_scenario_failed("setup: the toggle still reads SHOW after a tap");
    return;
  }
  check_page_layout("setup password shown layout");
}

void open_unusable() {
  start_sim_app({.has_saved_network = false, .has_wifi = false});
  advance_sim_app(3'000);  // the demo radio's scan answers
  if (!tap_sim_text("Grannen")) return;  // an open network: joins at once, the router is down
  advance_sim_app(app::kJoinTimeoutMs + 2'000);  // the join fails (or runs out its 20 s)
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text(word(CopyId::wifi_cant_join_detail), "the unusable page") ||
      !expect_text(word(CopyId::choose_network), "the unusable page")) {
    return;
  }
  check_page_layout("setup unusable layout");
}

void open_offline() {
  start_sim_app({.has_wifi = false});
  advance_sim_app(app::kJoinTimeoutMs + 2'000);  // the saved network never answers: the join times out
  lv_obj_update_layout(lv_screen_active());
  if (!expect_text(word(CopyId::tab_home), "HOME after the timeout") ||
      !expect_text(word(CopyId::tab_settings), "HOME after the timeout")) {
    return;
  }
  if (app::find_label_centre(word(CopyId::wifi_choose))) {
    set_sim_scenario_failed("setup: the Wi-Fi list shows although a network is saved");
  }
  check_page_layout("setup offline layout");
}

std::vector<SimStep> make_join_walk() {
  WalkSteps steps("setup.join", copy::Language::en);
  steps.expect(word(CopyId::wifi_choose));
  steps.tap("Hemma", "password", 600);
  steps.type_password("typed");
  steps.tap_key(word(CopyId::join), {}, 3'000);
  steps.expect(word(CopyId::tab_home)).expect(word(CopyId::tab_settings));
  steps.wait(300, "home");
  return steps.take();
}

}  // namespace

void add_sim_scenarios_setup(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "setup", open_list);
  add_sim_scenario(scenarios, "setup.password", open_password);
  add_sim_scenario(scenarios, "setup.unusable", open_unusable);
  add_sim_scenario(scenarios, "setup.offline", open_offline);
  add_sim_walk(scenarios, "setup.join", make_join_walk(), [] {
    start_sim_app({.has_saved_network = false});
    advance_sim_app(3'000);
  });
}

}  // namespace sim
