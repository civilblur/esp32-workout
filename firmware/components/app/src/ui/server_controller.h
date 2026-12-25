#pragma once
// Settings' Server page and the two pages behind it, pairing and the server address (internal to the app slice). It
// lives from the row's tap until back leaves the Server page. Every page change runs from a posted job, never inside
// the tap's own event; a job or a reply for a page that is no longer shown does nothing. The pairing code and the
// token are never logged. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "app/app.h"
#include "lvgl.h"
#include "sync/model/pairing_entry.h"
#include "sync/ui/server_page.h"

namespace app::ui {

// The clock time of the last full sync ("09:41"), or empty: what the sync state's words take.
std::string get_synced_clock_text(const server_sync::SyncStatus& status);

class ServerController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
  };

  ServerController(const AppPorts& ports, Hooks hooks);
  ~ServerController();
  ServerController(const ServerController&) = delete;
  ServerController& operator=(const ServerController&) = delete;

  void open();     // the Server page
  void refresh();  // the sync status changed: the Server page follows, in place

 private:
  enum class Shown { server, pairing, address };

  server_sync::ServerView make_view() const;
  void show_server();
  void show_pairing();
  // back_to and save_to: the server page or the pairing page.
  void show_address(Shown back_to, Shown save_to);
  void show(Shown shown);
  void count_page(Shown shown, lv_obj_t* screen);
  // `then` from the main loop, if the page asking is still on show.
  void post(std::function<void()> then);
  // A widget's callback that posts `then`, for the page being built.
  std::function<void()> on_tap(std::function<void()> then);
  void update_pairing();
  void type_digit(char digit);
  void delete_digit();
  void send_code();
  void apply_pair_result(server_sync::PairResult result);
  void unpair();
  void save_address(const std::string& typed, Shown save_to);

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Shown shown_ = Shown::server;
  uint32_t page_number_ = 0;  // bumped with every page loaded
  server_sync::ServerPage server_page_;
  server_sync::PairingPage pairing_page_;
  server_sync::AddressPage address_page_;
  server_sync::PairingEntry entry_;  // the code being typed: a secret
  bool has_unpair_failed_ = false;
};

}  // namespace app::ui
