// The boot screen (ui_kit::make_boot_screen), the first thing on the panel until the app starts:
//   start_up   the heading "SIBYL SYSTEM OS V<x.y.z>" centred on black (V0.0.0 in the simulator when no device build
//              has written tools/boot_version.py's header); the scenario fails when the heading has any other shape
#include <regex>
#include <string>
#include <vector>

#include "lvgl.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "ui_kit/ui/boot_screen.h"

namespace sim {
namespace {

// The first label's text under obj (the heading is the screen's only text).
bool find_text(lv_obj_t* obj, std::string* text) {
  if (lv_obj_check_type(obj, &lv_label_class)) {
    *text = lv_label_get_text(obj);
    return true;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (find_text(lv_obj_get_child(obj, static_cast<int32_t>(index)), text)) return true;
  }
  return false;
}

void open_boot() {
  lv_obj_t* screen = ui_kit::make_boot_screen(nullptr);
  std::string heading;
  static const std::regex kHeading{R"(^SIBYL SYSTEM OS V\d+\.\d+\.\d+$)"};
  if (!find_text(screen, &heading) || !std::regex_match(heading, kHeading)) {
    set_sim_scenario_failed("start_up: the heading is '" + heading + "', not SIBYL SYSTEM OS V<x.y.z>");
  }
}

}  // namespace

void add_sim_scenarios_start_up(std::vector<SimScenario>& scenarios) { add_sim_scenario(scenarios, "start_up", open_boot); }

}  // namespace sim
