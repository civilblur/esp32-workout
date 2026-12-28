#include "sim_scenarios.h"

#include "sim_app.h"

#include <deque>
#include <string>
#include <utility>

#include "lvgl.h"

namespace sim {

// Each area's scenarios live in sim/scenarios/sim_scenarios_<area>.cpp as `void add_sim_scenarios_<area>(...)`.
// Adding an area: one declaration and one call below.
void add_sim_scenarios_app(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_app_states(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_boot(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_display(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_entity_picker(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_exercises(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_home(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_home_assistant(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_music(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_routines(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_session(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_settings(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_server(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_setup(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_smoke(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_start_up(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_stats(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_triggers(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_rest_alarm(std::vector<SimScenario>& scenarios);
void add_sim_scenarios_ui_kit(std::vector<SimScenario>& scenarios);

void add_sim_scenario(std::vector<SimScenario>& scenarios, std::string_view name, std::function<void()> open,
                      uint32_t shot_after_ms) {
  static std::deque<std::string> names;  // deque: the string_views stay valid as it grows
  names.emplace_back(name);
  scenarios.push_back({names.back(), std::move(open), shot_after_ms});
}

void add_sim_walk(std::vector<SimScenario>& scenarios, std::string_view name, std::vector<SimStep> steps,
                  std::function<void()> open) {
  static std::deque<std::string> names;
  names.emplace_back(name);
  scenarios.push_back({names.back(), std::move(open), kDefaultShotAfterMs, std::move(steps)});
}

namespace {
std::string_view open_scenario_name;
}

std::string_view get_open_scenario_name() { return open_scenario_name; }

std::span<const SimScenario> get_sim_scenarios() {
  static const std::vector<SimScenario> scenarios = [] {
    std::vector<SimScenario> all;
    add_sim_scenarios_smoke(all);
    add_sim_scenarios_ui_kit(all);
    add_sim_scenarios_exercises(all);
    add_sim_scenarios_start_up(all);
    add_sim_scenarios_boot(all);
    add_sim_scenarios_app_states(all);
    add_sim_scenarios_setup(all);
    add_sim_scenarios_app(all);
    add_sim_scenarios_home(all);
    add_sim_scenarios_session(all);
    add_sim_scenarios_routines(all);
    add_sim_scenarios_stats(all);
    add_sim_scenarios_settings(all);
    add_sim_scenarios_display(all);
    add_sim_scenarios_server(all);
    add_sim_scenarios_home_assistant(all);
    add_sim_scenarios_entity_picker(all);
    add_sim_scenarios_music(all);
    add_sim_scenarios_triggers(all);
    add_sim_scenarios_rest_alarm(all);
    // Every open() records which scenario is on the display, and first stops a scenario's app and clears the top
    // layer (an alert lives there, over every screen).
    for (SimScenario& scenario : all) {
      scenario.open = [open = std::move(scenario.open), name = scenario.name] {
        stop_sim_app();
        lv_obj_clean(lv_layer_top());
        open_scenario_name = name;
        open();
      };
    }
    return all;
  }();
  return scenarios;
}

const SimScenario* get_sim_scenario(std::string_view name) {
  for (const SimScenario& scenario : get_sim_scenarios()) {
    if (scenario.name == name) return &scenario;
  }
  return nullptr;
}

}  // namespace sim
