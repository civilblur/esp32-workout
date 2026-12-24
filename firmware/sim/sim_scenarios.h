#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "sim_finger.h"

namespace sim {

inline constexpr uint32_t kDefaultShotAfterMs = 500;

// One state of the UI the simulator can open by name, e.g. "app" or "setup.password". Each is also a screenshot.
struct SimScenario {
  std::string_view name;       // "<area>" or "<area>.<state>", lower case
  std::function<void()> open;  // builds the screen and loads it
  uint32_t shot_after_ms = kDefaultShotAfterMs;  // headless: time run before the screenshot
  std::vector<SimStep> walk = {};  // not empty: a walk (add_sim_walk), run by `--walk`; neither listed nor shot
};

// Registers one scenario (the UI is English only: no language variants, the name is the scenario's own). The name is
// stored for the program's lifetime.
void add_sim_scenario(std::vector<SimScenario>& scenarios, std::string_view name, std::function<void()> open,
                      uint32_t shot_after_ms = kDefaultShotAfterMs);

// Registers a walk: the screen `open` builds, then the steps the finger takes (tools/sim.sh walk <name>). It is no
// screenshot: --list leaves it out. The name is stored for the program's lifetime.
void add_sim_walk(std::vector<SimScenario>& scenarios, std::string_view name, std::vector<SimStep> steps,
                  std::function<void()> open);

// Every scenario of every area, in area order. Areas live in sim/scenarios/sim_scenarios_<area>.cpp.
std::span<const SimScenario> get_sim_scenarios();

// Name of the scenario opened last (also by a tab bar press inside one), or empty.
std::string_view get_open_scenario_name();

// The scenario with this name, or nullptr.
const SimScenario* get_sim_scenario(std::string_view name);

}  // namespace sim
