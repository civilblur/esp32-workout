#pragma once
// The app scenarios' shared parts (sim/scenarios/sim_scenarios_app.cpp, sim_scenarios_setup.cpp): the real app
// (app::start_app) on the demo radio, the demo clock and a memory store, on the simulator's main loop.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "network/model/network_list.h"

namespace demo {
class DemoWifiRadio;
}

namespace sim {

// Stops the app a scenario started (app::stop_app, then its pending jobs dropped): every scenario's open calls it
// first (sim_scenarios.cpp), so the app never draws over another scenario.
void stop_sim_app();

struct AppStart {
  bool has_saved_network = true;  // "Hemma" saved (false: nothing saved, so the Wi-Fi list opens)
  bool has_wifi = true;           // the router answers
  bool is_clock_set = true;       // the clock kept its time (else SNTP sets it 2 s after the link comes up)
  bool is_safe_start = false;
  bool stops_at_boot_screen = false;  // returns with the boot screen up, before start_app (the start_up scenario)
  std::vector<network::AccessPoint> extra_networks = {};  // heard after the demo's three (DemoWifiRadio::add_network)
};

// Starts the app on the demo sources, Thursday 24 December 2026, 09:41 Stockholm time.
void start_sim_app(const AppStart& start);

// Moves the simulated time on with the app running (its jobs run as they come due).
void advance_sim_app(int64_t ms);

// The running app's demo radio (nullptr when none runs).
demo::DemoWifiRadio* get_sim_radio();

// The lines the app logged since it started (`setup step wifi_list`, `app: tab routines` …).
const std::vector<std::string>& get_sim_app_log();

// A tap on the visible text, as a finger's: the click goes to the clickable object under the text's centre. False
// (and the scenario failed) when there is no such text.
bool tap_sim_text(std::string_view text);

// Taps each of the five tabs by its label: the label is on the screen, the tap selects that tab (the app logs
// `app: tab <name>`), the frame is whole (check_tab_layout); ends back on HOME. Fails the scenario otherwise.
void check_app_tabs();

}  // namespace sim
