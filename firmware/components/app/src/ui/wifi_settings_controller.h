#pragma once
// SETTINGS' Wi-Fi page (internal to the app slice): the joined network with its signal, the saved ones, forget, and
// JOIN ANOTHER NETWORK (setup's screens in settings mode). It lives from the row's tap until back leaves the page. While
// its page shows it holds the network's three callbacks, chained to the previous holder; it gives them back before
// setup's screens open. No network's name is logged. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/app.h"
#include "lvgl.h"
#include "settings/ui/wifi_page.h"

namespace app::ui {

class SetupController;

class WifiSettingsController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
    std::function<void(std::string_view)> log;
  };

  WifiSettingsController(const AppPorts& ports, Hooks hooks);
  ~WifiSettingsController();
  WifiSettingsController(const WifiSettingsController&) = delete;
  WifiSettingsController& operator=(const WifiSettingsController&) = delete;

  void open();  // the page, and a scan for the joined network's signal

 private:
  void take_network();
  void give_back_network();
  settings::ui::WifiInput make_input() const;
  void show();
  void refresh();     // the page again when what it shows has changed
  void add_signal();  // on the joined row, once a scan has heard its network
  // `then` from the main loop, if the page asking is still on show: for whatever rebuilds or leaves the page.
  void post(std::function<void()> then);
  void apply_link(const network::WifiLink& link);
  void apply_join(network::JoinResult result);
  void ask_forget();
  void forget(const std::string& name);
  void join_saved(const std::string& name);
  void open_setup();
  void close_setup();

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<SetupController> setup_;  // while JOIN ANOTHER NETWORK's screens show
  bool has_network_ = false;                // the callbacks are ours
  std::function<void(const network::WifiLink&)> previous_on_link_changed_;
  std::function<void(std::vector<network::AccessPoint>)> previous_on_scan_done_;
  std::function<void(network::JoinResult)> previous_on_join_done_;
  uint32_t page_number_ = 0;  // bumped with every page loaded and left
  settings::ui::WifiPage page_;
  settings::ui::WifiInput shown_;  // what the page was built from
  bool has_signal_ = false;
  std::vector<network::AccessPoint> heard_;  // the last scan's
  std::string joining_;                      // the saved network tapped, while it joins
  std::optional<copy::CopyId> error_;
};

}  // namespace app::ui
