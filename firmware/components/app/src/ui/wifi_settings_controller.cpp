// WifiSettingsController: see wifi_settings_controller.h.
#include "wifi_settings_controller.h"

#include <utility>

#include "network/model/network_list.h"
#include "setup_controller.h"
#include "ui_kit/widgets.h"

namespace app::ui {

WifiSettingsController::WifiSettingsController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), hooks_(std::move(hooks)) {}

WifiSettingsController::~WifiSettingsController() {
  *alive_ = false;
  setup_.reset();  // gives the network's callbacks back
  give_back_network();
}

void WifiSettingsController::open() {
  take_network();
  show();
  ports_.network.start_scan();
}

void WifiSettingsController::take_network() {
  if (has_network_) return;
  has_network_ = true;
  network::NetworkService& network = ports_.network;
  const std::weak_ptr<bool> alive = alive_;
  previous_on_link_changed_ = network.on_link_changed;
  previous_on_scan_done_ = network.on_scan_done;
  previous_on_join_done_ = network.on_join_done;
  network.on_link_changed = [this, alive](const network::WifiLink& link) {
    if (alive.expired()) return;
    if (previous_on_link_changed_) previous_on_link_changed_(link);
    apply_link(link);
  };
  network.on_scan_done = [this, alive](std::vector<network::AccessPoint> heard) {
    if (alive.expired()) return;
    if (previous_on_scan_done_) previous_on_scan_done_(heard);
    heard_ = std::move(heard);
    add_signal();
  };
  network.on_join_done = [this, alive](network::JoinResult result) {
    if (alive.expired()) return;
    if (previous_on_join_done_) previous_on_join_done_(result);
    apply_join(result);
  };
}

void WifiSettingsController::give_back_network() {
  if (!has_network_) return;
  has_network_ = false;
  ports_.network.on_link_changed = std::move(previous_on_link_changed_);
  ports_.network.on_scan_done = std::move(previous_on_scan_done_);
  ports_.network.on_join_done = std::move(previous_on_join_done_);
}

settings::ui::WifiInput WifiSettingsController::make_input() const {
  return {.joined = ports_.network.get_current_ssid(),
          .saved = ports_.network.get_saved_ssids(),
          .joining = joining_,
          .error = error_};
}

void WifiSettingsController::post(std::function<void()> then) {
  ports_.scheduler.post_job(
      [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, then = std::move(then)] {
        if (!alive.expired() && page == page_number_) then();
      });
}

void WifiSettingsController::show() {
  shown_ = make_input();
  settings::ui::WifiView view = settings::ui::make_wifi_view(shown_);
  // The number of the page being built: a callback of an earlier page does nothing.
  const uint32_t page = page_number_ + 1;
  const auto guard = [this, alive = std::weak_ptr<bool>(alive_), page](std::function<void()> then) {
    return [this, alive, page, then = std::move(then)] {
      if (!alive.expired() && page == page_number_) then();
    };
  };
  view.on_back = guard([this] { post(hooks_.on_close); });
  view.on_joined_tap = guard([this] { ask_forget(); });
  for (settings::ui::WifiSavedRow& row : view.saved) {
    row.on_tap = guard([this, name = row.name] { post([this, name] { join_saved(name); }); });
  }
  view.on_join_another = guard([this] { post([this] { open_setup(); }); });
  page_ = settings::ui::open_wifi_page(view);
  page_number_ = page;
  has_signal_ = false;
  add_signal();
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(page_.screen, 0));
}

void WifiSettingsController::refresh() {
  if (setup_ || make_input() == shown_) return;
  const int32_t scroll = lv_obj_get_scroll_y(page_.column);
  show();
  lv_obj_update_layout(page_.screen);
  lv_obj_scroll_to_y(page_.column, scroll, LV_ANIM_OFF);
}

void WifiSettingsController::add_signal() {
  if (page_.joined_row == nullptr || has_signal_) return;
  for (const network::AccessPoint& point : heard_) {
    if (point.ssid != shown_.joined) continue;
    const auto bars = static_cast<int32_t>(network::to_signal_level(point.rssi_dbm)) + 1;  // weak 1 .. strong 3
    ui_kit::add_wifi_row_icons(page_.joined_row, point.is_secured, bars);
    has_signal_ = true;
    return;
  }
}

void WifiSettingsController::apply_link(const network::WifiLink& link) {
  if (link.status == network::WifiStatus::connected && link.ssid == joining_) joining_.clear();
  refresh();
}

// Only a saved network tapped here is reported; its failure is said under the header.
void WifiSettingsController::apply_join(network::JoinResult result) {
  if (joining_.empty()) return;
  joining_.clear();
  if (result == network::JoinResult::wrong_password) error_ = copy::CopyId::wifi_wrong_password;
  if (result == network::JoinResult::failed) error_ = copy::CopyId::wifi_cant_join_unnamed;
  refresh();
}

void WifiSettingsController::ask_forget() {
  const settings::ui::WifiView view = settings::ui::make_wifi_view(shown_);
  ui_kit::open_confirm(page_.screen, view.forget_question, view.forget, ui_kit::ButtonStyle::destructive,
                       [this, alive = std::weak_ptr<bool>(alive_), page = page_number_, name = shown_.joined] {
                         if (!alive.expired() && page == page_number_) post([this, name] { forget(name); });
                       });
}

void WifiSettingsController::forget(const std::string& name) {
  error_.reset();
  const shared::Result<void> result = ports_.network.erase_saved_network(name);
  if (!result) error_ = copy::CopyId::save_failed;
  refresh();
}

void WifiSettingsController::join_saved(const std::string& name) {
  error_.reset();
  joining_ = name;
  ports_.network.start_saved_join(name);
  refresh();
}

void WifiSettingsController::open_setup() {
  give_back_network();
  ++page_number_;  // the page is left
  joining_.clear();
  error_.reset();
  SetupController::Hooks hooks;
  const std::weak_ptr<bool> alive = alive_;
  hooks.adopt_screen = [this, alive] {
    if (!alive.expired() && hooks_.on_page) hooks_.on_page(lv_obj_get_child(lv_screen_active(), 0));
  };
  hooks.log = hooks_.log;
  setup_ = std::make_unique<SetupController>(ports_.network, ports_.clock, ports_.scheduler, std::move(hooks));
  // Posted: the controller is not freed inside its own callback.
  const auto close = [this, alive] {
    if (!alive.expired()) {
      post([this] { close_setup(); });
    }
  };
  setup_->start_from_settings(close, close);
}

void WifiSettingsController::close_setup() {
  if (!setup_) return;  // a second call: back and joined at once
  setup_.reset();
  open();
}

}  // namespace app::ui
