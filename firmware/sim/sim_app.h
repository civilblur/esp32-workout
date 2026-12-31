#pragma once
// The app scenarios' shared parts (sim/scenarios/sim_scenarios_app.cpp, sim_scenarios_setup.cpp): the real app
// (app::start_app) on the demo radio, the demo clock and a memory store, on the simulator's main loop.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "display/model/ha_choices.h"
#include "journal/model/record.h"
#include "network/model/network_list.h"
#include "lvgl.h"
#include "sim_memory_kv_store.h"

namespace demo {
class DemoHomeAssistant;
class DemoSyncServer;
class DemoWsClient;
class DemoWifiRadio;
class MemoryJournalFiles;
}

namespace display {
class ScreenService;
}

namespace history {
class TrainingStore;
}

namespace home_assistant {
class HaService;
}

namespace journal {
class JournalWriter;
}

namespace media {
class MediaSource;
}

namespace sim {

// Stops the app a scenario started (app::stop_app, then its pending jobs dropped): every scenario's open calls it
// first (sim_scenarios.cpp), so the app never draws over another scenario.
void stop_sim_app();

// The sync server (demo::DemoSyncServer, on the home network) as a start finds it.
struct SyncStart {
  bool is_paired = false;     // the address 192.168.8.178:8787 and a token of the server's in the `sync` store
  bool is_reachable = true;   // false: every request is network_unreachable
  bool is_acked = false;      // the sync marks say the server has every record written before the start
  bool has_address = false;   // the address alone, without a token: typed, not paired (is_paired writes it too)
};

// Home Assistant (demo::DemoHomeAssistant at demo::kDemoHaUrl) as a start finds it.
struct HaStart {
  bool is_logged_in = false;     // a session (demo::kDemoHaUrl, demo::kDemoHaUsername) in the `home_assistant` store
  bool is_reachable = true;      // false: every request and socket fails
  bool asks_two_factor = false;  // the right credentials get the two-factor step (code demo::kDemoHaCode)
  bool is_discoverable = true;   // FIND finds it
  bool is_admin = true;          // false: the user is not an administrator (POST /api/states answers 401)
};

struct AppStart {
  bool has_saved_network = true;  // "Hemma" saved (false: nothing saved, so the Wi-Fi list opens)
  bool has_wifi = true;           // the router answers
  bool is_clock_set = true;       // the clock kept its time (else SNTP sets it 2 s after the link comes up)
  bool is_safe_start = false;
  bool stops_at_boot_screen = false;  // returns with the boot screen up, before start_app (the start_up scenario)
  bool is_light = false;  // the store's theme is light (a SIM_LIGHT=1 run's is too)
  // A made-up music player (demo/demo_media_source.h). false: as the device, Home Assistant's media player
  // (home_assistant::HaMediaSource; the seed chooses none, so MUSIC is off), none in a safe start
  // (media::NoMediaSource).
  bool has_media = true;
  // Starts again on the memory stores and memory journal of the previous start_sim_app, as after a restart.
  bool keeps_stores = false;
  std::vector<network::AccessPoint> extra_networks = {};  // heard after the demo's three (DemoWifiRadio::add_network)
  // The journal. demo: 16 weeks of sessions up to Monday 21 December (demo/demo_training.h); year: demo::fill_demo_year; none: the seeds alone.
  enum class History { none, demo, year } history = History::demo;
  std::optional<int32_t> running_minutes_ago = {};  // a running session with 4 sets, the last that long ago
  bool is_journal_full = false;                     // no room for another record
  bool is_journal_unavailable = false;              // the journal can't be read
  bool is_journal_failing = false;                  // every write fails
  bool is_journal_read_only = false;                // the journal is read, nothing is written
  std::optional<int32_t> last_session_days_ago = {};  // the newest demo session moved to that many days before today
  // Written after the demo history: newer versions of seed records.
  std::vector<journal::Record> extra_records = {};
  // How long the app runs at once after start_app (no frames drawn); none: 3 s. The boot scenarios run less.
  std::optional<int64_t> settle_ms = {};
  // is_paired and is_acked are the stores' (a keeps_stores start keeps what it has), is_reachable the server's.
  SyncStart sync = {};
  // The service starts with the app (not in a safe start), as plan 6a Task 9 will have start_app do.
  HaStart ha = {};
  // The Home Assistant choices as plan 6b left them in NVS `display`: a normal start moves them into the ha_settings
  // record (ruling R27). None: NVS as stored (nothing, or what a keeps_stores start kept).
  std::optional<display::HaChoices> ha_choices = {};
  // The reminder takeover runs (AppPorts::reminder_store, NVS `reminder`). Off by default: the demo's last session is 3
  // days back, so the reminder is due and the takeover would lie over every other scenario's screens.
  bool has_reminder_takeover = false;
  // The screen rotation in NVS `display` (GLOSSARY "Screen rotation"), turned before the boot screen as app_main does.
  // None: NVS as stored (nothing, or what a keeps_stores start kept).
  std::optional<int32_t> rotation_deg = {};
};

// Starts the app on the demo sources, Thursday 24 December 2026, 09:41 Stockholm time.
void start_sim_app(const AppStart& start);

// Moves the simulated time on with the app running (its jobs run as they come due).
void advance_sim_app(int64_t ms);

// Draws frames for ms of LVGL time (16 ms each), as the headless run does: animations and LVGL timers move (the boot
// screen types its lines), and the main loop's time goes on with them. Headless only (a window's ticks are its own).
void run_sim_frames(int64_t ms);

// The running app's demo radio (nullptr when none runs).
demo::DemoWifiRadio* get_sim_radio();

// What the running app was handed (AppPorts::store, ::training); nullptr when none runs.
shared::KvStore* get_sim_app_store();
shared::KvStore* get_sim_reminder_store();  // NVS `reminder` (the reminder takeover's dismissal)
history::TrainingStore* get_sim_training();
media::MediaSource* get_sim_media();  // AppPorts::media
demo::DemoSyncServer* get_sim_sync_server();  // the server behind AppPorts::sync
demo::DemoWsClient* get_sim_changes_socket();  // the changes channel's socket (AppPorts::changes)
int64_t get_sim_unix_ms();                      // the app's wall clock
demo::DemoHomeAssistant* get_sim_home_assistant();  // Home Assistant behind AppPorts::home_assistant
home_assistant::HaService* get_sim_ha_service();      // AppPorts::home_assistant
display::ScreenService* get_sim_screen();     // AppPorts::screen
float get_sim_backlight_pct();                // the level it last gave the board (100 before any)
// The writer the app's journal jobs go through (a sync job put in flight by a scenario).
journal::JournalWriter* get_sim_journal_writer();

// Every write to the `network` namespace refused (a failing flash), or taken again.
void set_sim_network_store_refusing(bool is_refusing);

// The memory behind the running app's stores (the safe start's wrappers bypassed).
struct SimStores {
  const SimMemoryKvStore* app = nullptr;
  const SimMemoryKvStore* network = nullptr;
  const SimMemoryKvStore* clock = nullptr;
  const SimMemoryKvStore* sync = nullptr;
  const SimMemoryKvStore* display = nullptr;
  const demo::MemoryJournalFiles* journal = nullptr;
};
SimStores get_sim_stores();

// Every key, value and journal file behind those stores, as one text.
std::string describe_sim_stores();

// describe_sim_stores() as the latest start found them: after the demo journal was written, before the app's journal
// was opened.
const std::string& get_sim_stores_at_start();

// The lines the app logged since it started (`setup step wifi_list`, `app: tab routines` …).
const std::vector<std::string>& get_sim_app_log();

// What a finger on the visible text would press: the clickable object under its centre. nullptr when there is no such
// text, or a tap there does nothing (the screen itself, a scroll column, a disabled object).
lv_obj_t* find_sim_tap_target(std::string_view text);

// A tap on the visible text, as a finger's. False (and the scenario failed) when there is nothing to press.
bool tap_sim_text(std::string_view text);

// Taps each of the five tabs by its label: the label is on the screen, the tap selects that tab (the app logs
// `app: tab <name>`), the frame is whole (check_tab_layout); ends back on HOME. Fails the scenario otherwise.
void check_app_tabs();

}  // namespace sim
