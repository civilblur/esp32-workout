// SetupController: the Wi-Fi first-run screens wired to setup_flow and NetworkService (pattern: the Wi-Fi parts of
// esp32-commute-simple's setup_controller.cpp). LVGL code, not host-tested; the order it follows is.
#include "setup_controller.h"

#include <algorithm>
#include <utility>

#include "network/model/network_list.h"
#include "network/model/wifi_credentials.h"
#include "setup/setup_views.h"

namespace app::ui {
namespace {

int32_t to_signal_bars(int8_t rssi_dbm) {
  switch (network::to_signal_level(rssi_dbm)) {
    case network::SignalLevel::weak: return 1;
    case network::SignalLevel::fair: return 2;
    case network::SignalLevel::strong: return 3;
  }
  return 1;
}

setup::WifiNetwork to_wifi_network(const network::AccessPoint& point) {
  return {point.ssid, to_signal_bars(point.rssi_dbm), point.is_secured};
}

}  // namespace

SetupController::SetupController(network::NetworkService& network, const local_time::ClockService& clock,
                                 shared::Scheduler& scheduler, Hooks hooks)
    : network_(network), clock_(clock), scheduler_(scheduler), hooks_(std::move(hooks)) {}

SetupController::~SetupController() {
  *alive_ = false;
  network_.on_scan_done = {};
  network_.on_join_done = {};
  network_.on_link_changed = std::move(previous_on_link_changed_);
}

std::function<void()> SetupController::guard(std::function<void()> action) {
  return [alive = std::weak_ptr<bool>(alive_), action = std::move(action)] {
    if (!alive.expired()) action();
  };
}

void SetupController::take_network_callbacks() {
  const std::weak_ptr<bool> alive = alive_;
  network_.on_scan_done = [this, alive](std::vector<network::AccessPoint> networks) {
    if (!alive.expired()) on_scan_done(std::move(networks));
  };
  network_.on_join_done = [this, alive](network::JoinResult result) {
    if (!alive.expired()) on_join_done(result);
  };
  // An auto-join of a saved network reports through the link, not on_join_done; the earlier listener keeps hearing it.
  previous_on_link_changed_ = network_.on_link_changed;
  network_.on_link_changed = [this, alive](const network::WifiLink& link) {
    if (alive.expired()) return;
    if (previous_on_link_changed_) previous_on_link_changed_(link);
    on_link_changed(link);
  };
}

void SetupController::start_from_settings(std::function<void()> on_back, std::function<void()> on_joined) {
  is_from_settings_ = true;
  on_back_ = std::move(on_back);
  on_joined_ = std::move(on_joined);
  take_network_callbacks();
  state_.is_clock_synced = clock_.is_known();
  state_ = next_setup_state(state_, BootWithoutNetwork{});
  enter_step();  // a scan
  show();
}

void SetupController::start() {
  take_network_callbacks();
  state_.is_clock_synced = clock_.is_known();
  if (network_.has_credentials()) {
    // The saved network being joined (newest first), for the page that may follow; shown, never logged.
    const std::vector<std::string> saved = network_.get_saved_ssids();
    if (!saved.empty()) chosen_network_.ssid = saved.front();
    apply(BootWithNetwork{});  // joining: shown, 20 s at most
    if (state_.step == SetupStep::joining && network_.get_link().status == network::WifiStatus::connected) {
      apply(JoinDone{network::JoinResult::connected});  // already on its network
    }
    return;
  }
  state_ = next_setup_state(state_, BootWithoutNetwork{});
  enter_step();  // the first scan
  show();
}

void SetupController::apply(const SetupEvent& event) {
  const SetupStep before = state_.step;
  state_ = next_setup_state(state_, event);
  if (state_.step == before) return;
  enter_step();
  if (state_.step == SetupStep::done) {
    // The password has done its job: password_, this controller's copy, is overwritten and emptied. Other copies are
    // not wiped here (the password page's text area, the credentials the network service keeps to rejoin).
    std::fill(password_.begin(), password_.end(), '\0');
    password_.clear();
    const std::function<void()> finished = is_from_settings_ ? on_joined_ : hooks_.on_done;
    if (finished) finished();
    return;
  }
  show();
}

// What a step does when it is entered (not when it is shown again).
void SetupController::enter_step() {
  if (hooks_.log) hooks_.log(std::string("setup step ") + std::string(to_step_name(state_.step)));
  switch (state_.step) {
    case SetupStep::wifi_list:
      is_5ghz_help_shown_ = false;
      if (!is_scanning_) {
        is_scanning_ = true;
        network_.start_scan();
      }
      break;
    case SetupStep::wifi_password:
      break;  // typing: no join yet, so no timeout
    case SetupStep::joining: {
      // The join gets kJoinTimeoutMs from here; then the flow says the network can't be used.
      const uint32_t generation = ++join_generation_;
      const std::weak_ptr<bool> alive = alive_;
      scheduler_.post_delayed_job(kJoinTimeoutMs, [this, alive, generation] {
        if (alive.expired() || generation != join_generation_ || state_.step != SetupStep::joining) return;
        apply(JoinTimedOut{});
      });
      break;
    }
    case SetupStep::wifi_unusable:
    case SetupStep::done:
      break;
  }
}

void SetupController::show() {
  switch (state_.step) {
    case SetupStep::wifi_list: return open_wifi_list();
    case SetupStep::wifi_password: return open_wifi_password();
    case SetupStep::wifi_unusable: return open_wifi_unusable();
    case SetupStep::joining:
      // A password was typed: its page shows "Joining…"; an open or saved network: the list shows the join.
      return is_joining_with_password_ ? open_wifi_password() : open_wifi_list();
    case SetupStep::done: return;
  }
}

void SetupController::open_wifi_list() {
  if (is_5ghz_help_shown_) {
    setup::WifiUnusableView help{
        .language = get_mode(), .problem = setup::WifiProblem::only_5ghz, .network_name = {}};
    const auto back_to_list = guard([this] {
      is_5ghz_help_shown_ = false;
      open_wifi_list();
    });
    setup::open_wifi_unusable(help, back_to_list, {});
    if (hooks_.adopt_screen) hooks_.adopt_screen();
    return;
  }
  setup::WifiListView view{.language = get_mode(), .networks = {}};
  listed_.clear();
  for (size_t index = 0; index < networks_.size(); ++index) {
    view.networks.push_back(to_wifi_network(networks_[index]));
    listed_.push_back(index);
  }
  view.is_scanning = is_scanning_;
  view.is_empty_scan = has_scanned_ && networks_.empty();
  const bool is_joining = state_.step == SetupStep::joining;
  // The row by the network's name: a scan since the tap may have changed the order.
  if (is_joining && is_joining_open_network_) {
    for (size_t row = 0; row < listed_.size(); ++row) {
      if (networks_[listed_[row]].ssid == chosen_network_.ssid) view.joining_row = row;
    }
  }
  view.is_joining = is_joining && !view.joining_row;  // a saved network at boot: the list's spinner, no row
  setup::open_wifi_list(
      view, on_back_ ? guard(on_back_) : std::function<void()>{}, [this, alive = std::weak_ptr<bool>(alive_)](size_t row) {
        if (!alive.expired()) choose_network(row);
      },
      guard([this] {
        is_5ghz_help_shown_ = true;
        open_wifi_list();
      }));
  if (hooks_.adopt_screen) hooks_.adopt_screen();
}

void SetupController::choose_network(size_t row) {
  if (state_.step != SetupStep::wifi_list || row >= listed_.size() || listed_[row] >= networks_.size()) return;
  chosen_network_ = networks_[listed_[row]];
  password_.clear();
  is_password_shown_ = false;
  password_error_.reset();
  is_joining_with_password_ = false;
  const bool is_locked = chosen_network_.is_secured;
  is_joining_open_network_ = !is_locked;  // set before apply() draws the joining list
  apply(NetworkPicked{is_locked});
  if (!is_locked && state_.step == SetupStep::joining) network_.start_join({chosen_network_.ssid, ""});
}

void SetupController::open_wifi_password() {
  setup::WifiPasswordView view{.language = get_mode(), .network_name = {}, .typed = {}};
  view.network_name = chosen_network_.ssid;
  view.typed = password_;
  view.is_shown = is_password_shown_;
  view.is_joining = state_.step == SetupStep::joining;
  view.error = password_error_;
  view.is_password_ready = network::is_wpa_password;
  const std::weak_ptr<bool> alive = alive_;
  setup::open_wifi_password(
      view, guard([this] { apply(Back{}); }),
      [this, alive](const std::string& password) {
        if (!alive.expired()) start_join(password);
      },
      [this, alive](bool is_shown) {
        if (!alive.expired()) is_password_shown_ = is_shown;
      },
      [this, alive](const std::string& typed) {
        if (!alive.expired()) password_ = typed;
      });
  if (hooks_.adopt_screen) hooks_.adopt_screen();
}

void SetupController::start_join(const std::string& password) {
  if (state_.step != SetupStep::wifi_password) return;
  password_ = password;
  // The JOIN key is ready only for a WPA password, so an invalid one never gets here; if it does, nothing is tried.
  if (!network::is_wpa_password(password)) return;
  const auto credentials = network::make_wifi_credentials(chosen_network_.ssid, password);
  if (!credentials) return;
  password_error_.reset();
  is_joining_with_password_ = true;
  apply(PasswordEntered{});  // shows the page again with the spinner
  network_.start_join(*credentials);
}

void SetupController::on_scan_done(std::vector<network::AccessPoint> networks) {
  is_scanning_ = false;
  has_scanned_ = true;
  networks_ = std::move(networks);
  if (state_.step == SetupStep::wifi_list) open_wifi_list();
}

// Only the join the user started ends here (an auto-join of a saved network reports through the link).
void SetupController::on_join_done(network::JoinResult result) {
  if (state_.step != SetupStep::joining) return;
  // The router refused the typed password: the page comes back with the text kept and this line until the next JOIN.
  if (result == network::JoinResult::wrong_password && state_.is_password_join &&
      !state_.is_saved_network_at_boot) {
    password_error_ = copy::CopyId::wifi_wrong_password;
  }
  apply(JoinDone{result});
}

void SetupController::try_again() {
  if (state_.step != SetupStep::wifi_unusable) return;
  apply(TryAgain{});
  if (state_.step != SetupStep::joining) return;
  const auto credentials =
      network::make_wifi_credentials(chosen_network_.ssid, state_.is_password_join ? password_ : std::string{});
  if (credentials) network_.start_join(*credentials);
}

void SetupController::on_link_changed(const network::WifiLink& link) {
  if (link.status != network::WifiStatus::connected) return;
  // From Settings the device may be on another network all along: only the picked one, once it was tried, ends the flow.
  const bool was_tried = state_.step == SetupStep::joining || state_.step == SetupStep::wifi_unusable;
  if (is_from_settings_ && (!was_tried || link.ssid != chosen_network_.ssid)) return;
  // Connected in any step (auto-join of a saved network, or a slow router coming up after the timeout): setup is done.
  apply(LinkConnected{});
}

void SetupController::open_wifi_unusable() {
  setup::WifiUnusableView view{
      .language = get_mode(), .problem = setup::WifiProblem::cant_join, .network_name = {}};
  view.network_name = chosen_network_.ssid;
  setup::open_wifi_unusable(view, guard([this] { apply(Back{}); }), guard([this] { try_again(); }));
  if (hooks_.adopt_screen) hooks_.adopt_screen();
}

}  // namespace app::ui
