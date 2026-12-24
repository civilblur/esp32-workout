// The boot screen (ui_kit::make_boot_screen), the first thing on the panel until the app starts:
//   start_up   the start path the device takes up to its boot screen (start_sim_app shows it as app_main does): the
//              heading "SIBYL SYSTEM OS V<x.y.z>" centred on black (V0.0.0 in the simulator when no device build has
//              written tools/boot_version.py's header); fails when the heading has any other shape
//   start_up.handover   the same start, then start_app: the heading is gone and the first screen (the Wi-Fi list) is up
#include <regex>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "ui_kit/model/boot_heading.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

// The first label under obj.
lv_obj_t* find_label(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_label_class)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_label(lv_obj_get_child(obj, static_cast<int32_t>(index)))) return found;
  }
  return nullptr;
}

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

// The heading on the screen, or failure when it has any other shape. Empty when the screen has no text at all.
std::string read_heading() {
  std::string heading;
  if (!find_text(lv_screen_active(), &heading)) return {};
  return heading;
}

// The start path the device takes: the panel comes up, app_main shows the boot screen, start_app follows.
void open_boot() {
  start_sim_app({.stops_at_boot_screen = true});
  const std::string heading = read_heading();
  static const std::regex kHeading{R"(^SIBYL SYSTEM OS V\d+\.\d+\.\d+$)"};
  if (!std::regex_match(heading, kHeading)) {
    set_sim_scenario_failed("start_up: the heading is '" + heading + "', not SIBYL SYSTEM OS V<x.y.z>");
  }
  // One line (title line box 32 px) that fits the 440 px between the margins.
  const int32_t width = ui_kit::text_width(ui_kit::Role::title, ui_kit::make_boot_heading("1.2.3"));
  if (width > 440) set_sim_scenario_failed("start_up: the heading is " + std::to_string(width) + " px wide, over 440");
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* label = find_label(lv_screen_active());
  if (label == nullptr || lv_obj_get_height(label) != 32) {
    set_sim_scenario_failed("start_up: the heading is not one 32 px line");
  }
}

// start_app replaces the boot screen: the heading is gone, the app's first screen shows, no boot screen is left over.
void open_handover() {
  start_sim_app({.has_saved_network = false});
  const std::string heading = read_heading();
  if (heading.rfind("SIBYL SYSTEM OS", 0) == 0) {
    set_sim_scenario_failed("start_up.handover: the boot screen is still the active screen");
  }
  if (!app::find_label_centre(std::string(copy::get_copy(copy::CopyId::wifi_choose, copy::Language::en)))) {
    set_sim_scenario_failed("start_up.handover: the app's first screen (the Wi-Fi list) is not up");
  }
}

}  // namespace

void add_sim_scenarios_start_up(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "start_up", open_boot);
  add_sim_scenario(scenarios, "start_up.handover", open_handover);
}

}  // namespace sim
