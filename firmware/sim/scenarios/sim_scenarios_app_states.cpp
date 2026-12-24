// The states of the app itself, not of one feature:
//   app_states   the safe start (after 3 crashes in a row): the real app started in safe mode shows the one screen,
//                "The screen restarted several times", "Your settings are saved." and the button "Start again"; no
//                Wi-Fi is started (the demo radio stays untouched)
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"

namespace sim {
namespace {

void open_safe_start() {
  start_sim_app({.is_safe_start = true});
  for (const copy::CopyId id : {copy::CopyId::safe_start, copy::CopyId::safe_start_detail, copy::CopyId::safe_start_retry}) {
    const std::string text(copy::get_copy(id, copy::Language::en));
    if (!app::find_label_centre(text)) set_sim_scenario_failed("app_states: the safe start shows no '" + text + "'");
  }
  check_page_layout("safe start layout");
}

}  // namespace

void add_sim_scenarios_app_states(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "app_states", open_safe_start);
}

}  // namespace sim
