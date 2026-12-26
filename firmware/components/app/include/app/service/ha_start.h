#pragma once
// Home Assistant in the app's start (plan 6a Task 9; as NERV OS's app_start): in a normal start the stored session is
// read at once (the Settings row knows it before Wi-Fi), the workout server's address goes on the outgoing allowlist
// straight from sync (never waiting on the server, D3) and again after each address the Server page saves, HaService
// starts at the first link up and hears every link change after. A safe start does none of it: HaService is never
// started, never connects, and reads nothing. Main loop only. Pure: AppController (src/ui/app_controller.cpp) holds
// one.
#include "app/model/start_plan.h"
#include "home_assistant/service/ha_service.h"
#include "sync/service/sync_service.h"

namespace app {

class HaStart {
 public:
  HaStart(::home_assistant::HaService& ha, const server_sync::SyncService& sync, StartMode mode)
      : ha_(ha), sync_(sync), mode_(mode) {}

  // After sync.start() (its address read from the store), before the network starts.
  void start();
  // The Wi-Fi link: the first up starts HaService; every change goes to set_network_up.
  void set_link_up(bool is_up);
  // Sync's server address as it is now (none: empty) onto Home Assistant's allowlist. start() calls it; the app calls
  // it again each time the Server page saves an address (an unpaired device's new address changes no sync status).
  void refresh_server_address();

 private:
  bool is_normal() const { return mode_ == StartMode::normal; }

  ::home_assistant::HaService& ha_;
  const server_sync::SyncService& sync_;
  const StartMode mode_;
  bool is_ha_started_ = false;
};

}  // namespace app
