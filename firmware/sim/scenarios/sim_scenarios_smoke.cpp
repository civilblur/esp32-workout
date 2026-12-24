// "smoke": the harness check (a black screen with one label), left out of the screenshot index.
#include <vector>

#include "lvgl.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "ui_kit/widgets.h"

namespace sim {

void add_sim_scenarios_smoke(std::vector<SimScenario>& scenarios) {
  scenarios.push_back({"smoke", [] {
                         lv_obj_t* screen = ui_kit::make_screen();
                         lv_obj_center(ui_kit::text(screen, ui_kit::Role::item, "SIBYL SYSTEM OS"));
                         lv_screen_load(screen);
                       }});
}

}  // namespace sim
