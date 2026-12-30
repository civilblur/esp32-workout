// Desktop simulator entry point.
//   sibyl_sim [--scenario <name>]                           window mode (default: the first scenario)
//   sibyl_sim --scenario <name> --headless --shot <png>     render to memory, write a screenshot, exit
//   sibyl_sim --scenario <name> --headless --run-ms <ms>    run that long instead of the scenario's shot delay
//   sibyl_sim --list                                        print scenario names
// Exit codes: 0 ok, 1 screenshot failed, 2 bad arguments or unknown scenario, 3 the scenario reported a failure.
#include <SDL2/SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>

#include "lvgl.h"
#include "sim_display.h"
#include "sim_glyph_store.h"
#include "sim_layout_check.h"
#include "sim_text_check.h"
#include "sim_scenarios.h"
#include "ui_kit/tokens.h"

namespace {

constexpr uint32_t kHeadlessFrameMs = 16;
constexpr uint32_t kWindowFrameMaxMs = 16;

struct SimOptions {
  std::string scenario_name;
  bool is_headless = false;
  bool has_list = false;
  bool has_walk = false;
  std::optional<std::string> shot_path;
  std::optional<uint32_t> run_ms;  // headless: run this long instead of the scenario's shot delay
};

std::optional<SimOptions> parse_options(int argc, char** argv) {
  SimOptions options;
  for (int arg_index = 1; arg_index < argc; ++arg_index) {
    const std::string_view arg = argv[arg_index];
    const bool has_value = arg_index + 1 < argc;
    if (arg == "--scenario" && has_value) {
      options.scenario_name = argv[++arg_index];
    } else if (arg == "--shot" && has_value) {
      options.shot_path = argv[++arg_index];
    } else if (arg == "--run-ms" && has_value) {
      options.run_ms = static_cast<uint32_t>(std::strtoul(argv[++arg_index], nullptr, 10));
    } else if (arg == "--headless") {
      options.is_headless = true;
    } else if (arg == "--walk") {
      options.has_walk = true;
    } else if (arg == "--list") {
      options.has_list = true;
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", argv[arg_index]);
      return std::nullopt;
    }
  }
  return options;
}

void show_scenario_names(std::FILE* stream) {
  for (const sim::SimScenario& scenario : sim::get_sim_scenarios()) {
    if (!scenario.walk.empty()) continue;  // a walk is no screen
    std::fprintf(stream, "%.*s\n", static_cast<int>(scenario.name.size()), scenario.name.data());
  }
}

// Runs run_ms of virtual time, frame by frame.
void run_headless_frames(uint32_t run_ms) {
  for (uint32_t elapsed_ms = 0; elapsed_ms <= run_ms; elapsed_ms += kHeadlessFrameMs) {
    lv_timer_handler();
    lv_tick_inc(kHeadlessFrameMs);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<SimOptions> options = parse_options(argc, argv);
  if (!options) return 2;
  if (options->shot_path && !options->is_headless) {
    std::fprintf(stderr, "--shot needs --headless\n");
    return 2;
  }
  if (options->has_list) {
    show_scenario_names(stdout);
    return 0;
  }

  const std::span<const sim::SimScenario> all_scenarios = sim::get_sim_scenarios();
  const sim::SimScenario* scenario =
      options->scenario_name.empty() ? (all_scenarios.empty() ? nullptr : &all_scenarios.front())
                                     : sim::get_sim_scenario(options->scenario_name);
  if (scenario == nullptr) {
    std::fprintf(stderr, "unknown scenario '%s'; scenarios:\n", options->scenario_name.c_str());
    show_scenario_names(stderr);
    return 2;
  }

  // SIM_LIGHT=1: the light appearance (owner decision 2026-12-03: Light and Dark, Dark by default).
  if (const char* light = std::getenv("SIM_LIGHT"); light != nullptr && std::string_view(light) == "1") {
    ui_kit::set_appearance(ui_kit::Appearance::light);
  }
  lv_init();
  sim::start_sim_cjk_font();
  if (options->is_headless) {
    sim::start_sim_headless();
  } else {
    lv_tick_set_cb([] { return SDL_GetTicks(); });
    sim::start_sim_window();
  }
  if (options->has_walk) sim::start_sim_finger();  // before the screen, as the panel's touch
  scenario->open();

  if (options->has_walk) {
    if (!options->is_headless || scenario->walk.empty()) {
      std::fprintf(stderr, "--walk needs --headless and a walk's name\n");
      return 2;
    }
    const bool is_walked = sim::run_sim_walk(scenario->walk) && !sim::has_sim_failure();
    std::printf("walk %.*s: %s\n", static_cast<int>(scenario->name.size()), scenario->name.data(),
                is_walked ? "ok" : "FAILED");
    return is_walked ? 0 : 3;
  }
  if (options->is_headless) {
    run_headless_frames(options->run_ms.value_or(scenario->shot_after_ms));
    sim::check_text_layout(scenario->name);  // every scenario, on its settled screen
    if (!sim::has_sim_failure()) sim::check_layout_system(scenario->name);
    // A failed scenario still writes its screenshot, to look at what failed; the failure wins the exit code.
    const bool is_written = !options->shot_path || sim::write_screen_png(*options->shot_path);
    if (sim::has_sim_failure()) return 3;
    if (!is_written) {
      std::fprintf(stderr, "could not write %s\n", options->shot_path->c_str());
      return 1;
    }
    return 0;
  }

  while (sim::is_sim_window_open()) {
    const uint32_t idle_ms = lv_timer_handler();
    std::this_thread::sleep_for(std::chrono::milliseconds(idle_ms < kWindowFrameMaxMs ? idle_ms : kWindowFrameMaxMs));
  }
  return 0;
}
