#pragma once
// The first-run setup on the screen (internal to the app slice): the Wi-Fi screens (components/setup) wired to
// app/model/setup_flow (the order) and to network::NetworkService (scan, join). It posts join_timed_out after
// kJoinTimeoutMs in `joining`. It never logs a network name or a password: the log gets the step's name only.
//
// Settings' Wi-Fi page runs the same screens for JOIN ANOTHER NETWORK (start_from_settings): the list has a back, and
// only a join of the picked network ends the flow.
//
// Every screen it opens is handed to the app's own screen ownership (hooks.adopt_screen: the screen it replaces is
// freed). Everything runs on the main loop.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/model/setup_flow.h"
#include "copy/language.h"
#include "local_time/service/clock_service.h"
#include "network/service/network_service.h"
#include "setup/setup_views.h"
#include "shared/port/scheduler.h"

namespace app::ui {

class SetupController {
 public:
  struct Hooks {
    std::function<void()> adopt_screen;                  // the screen just loaded is the app's
    std::function<void()> on_done;                       // the flow reached `done`: the app opens HOME
    std::function<void(std::string_view)> log;           // `setup step <name>` and nothing else (never a name or password)
  };

  SetupController(network::NetworkService& network, const local_time::ClockService& clock, shared::Scheduler& scheduler,
                  Hooks hooks);
  ~SetupController();
  SetupController(const SetupController&) = delete;
  SetupController& operator=(const SetupController&) = delete;

  // The first screen: boot_with_network when a saved network exists (joining, 20 s at most; only reached when one was
  // saved during the boot screen's NOT SET UP hold, as the boot screen joins a saved network itself), else the list.
  void start();
  // The list at once, from Settings: on_back from the list's back, on_joined when the picked network is joined (called
  // in the place of Hooks::on_done). Both come from inside an event or a network callback: the owner must not free this
  // controller before they return.
  void start_from_settings(std::function<void()> on_back, std::function<void()> on_joined);
  SetupStep get_step() const { return state_.step; }

 private:
  void take_network_callbacks();
  void apply(const SetupEvent& event);
  void enter_step();
  void show();
  void open_wifi_list();
  void open_wifi_password();
  void open_wifi_unusable();
  void on_scan_done(std::vector<network::AccessPoint> networks);
  void on_join_done(network::JoinResult result);
  void on_link_changed(const network::WifiLink& link);
  void choose_network(size_t row);
  void try_again();
  void start_join(const std::string& password);
  std::function<void()> guard(std::function<void()> action);
  copy::LanguageMode get_mode() const { return {copy::Language::en, std::nullopt}; }

  network::NetworkService& network_;
  const local_time::ClockService& clock_;
  shared::Scheduler& scheduler_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  bool is_from_settings_ = false;
  std::function<void()> on_back_;    // the list's, from Settings
  std::function<void()> on_joined_;  // from Settings
  SetupState state_;
  std::function<void(const network::WifiLink&)> previous_on_link_changed_;
  std::vector<network::AccessPoint> networks_;
  bool is_scanning_ = false;
  bool has_scanned_ = false;
  std::vector<size_t> listed_;  // list row → networks_ index
  network::AccessPoint chosen_network_{};
  bool is_joining_with_password_ = false;  // the join the user typed a password for (its page keeps the spinner)
  bool is_joining_open_network_ = false;   // an open network was picked: its row, found by name, says "Joining…"
  bool is_5ghz_help_shown_ = false;        // "Don't see your network?": the page's own sub-state, no flow step
  std::string password_;
  bool is_password_shown_ = false;
  std::optional<copy::CopyId> password_error_;  // the router refused the typed password
  uint32_t join_generation_ = 0;  // one join timeout per visit of `joining`
};

}  // namespace app::ui
