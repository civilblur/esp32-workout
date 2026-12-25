#pragma once
// The boot sequence on the boot screen (internal to the app slice; GLOSSARY "Boot screen"): app/model/boot_sequence
// (the order and the timeouts) fed by the training store's count, the network's link and the clock, shown through
// app/ui/boot_view_copy on the boot screen app_main put up. It never logs a network name: the log gets the steps only
// (`boot: network joining`, `boot: coefficient 67 clear`, `boot: home`).
//
// Everything runs on the main loop. The app forwards the link and the clock to it (AppController owns those callbacks).
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

#include "app/app.h"
#include "app/model/boot_sequence.h"
#include "app/ui/boot_view_copy.h"
#include "network/model/wifi_link.h"

namespace app::ui {

class BootController {
 public:
  struct Hooks {
    std::function<void(BootExit)> on_exit;       // home or setup, posted (never inside a network or clock callback)
    std::function<void(std::string_view)> log;
  };

  BootController(const AppPorts& ports, Hooks hooks);
  ~BootController();
  BootController(const BootController&) = delete;
  BootController& operator=(const BootController&) = delete;

  // A normal start: the training log loaded, then the network started (has_saved_network: NetworkService's answer once
  // started), and the link and the clock as they are now.
  void start(bool has_saved_network);
  // The safe start: the screen keeps its safe state; START AGAIN calls restart.
  void start_safe(std::function<void()> restart);

  void on_link_changed(const network::WifiLink& link);
  void on_clock_known();

 private:
  void apply(const BootEvent& event);
  void show();
  void post_deadline();
  void log_changes(const BootState& before);
  int64_t now_ms() const { return ports_.wall_clock.get_uptime_ms(); }

  const AppPorts& ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  BootState state_;
  BootFacts facts_;
  bool has_exited_ = false;
  std::function<void()> restart_;
};

}  // namespace app::ui
