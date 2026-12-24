// The real app (app::start_app) on the demo radio and clock:
//   app   a saved network ("Hemma") joins, the setup is done, and the app ends on the frame: the clock "09:41" in the
//         status bar, an empty HOME content area, the five tabs with HOME selected. Then (check_app_tabs) the finger
//         taps each tab by its label, ends on HOME again, and the screen is checked for clipped text.
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"

namespace sim {
namespace {

void open_app() {
  start_sim_app({});
  advance_sim_app(1'000);
  lv_obj_update_layout(lv_screen_active());
  if (!app::find_label_centre("09:41")) set_sim_scenario_failed("app: the status bar shows no clock 09:41");
  check_tab_layout("home layout");
  check_app_tabs();
}

}  // namespace

void add_sim_scenarios_app(std::vector<SimScenario>& scenarios) { add_sim_scenario(scenarios, "app", open_app); }

}  // namespace sim
