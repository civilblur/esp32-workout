#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "network/model/network_list.h"
#include "network/model/saved_networks.h"
#include "network/model/wifi_credentials.h"
#include "network/model/wifi_link.h"
#include "network/port/wifi_radio.h"
#include "network/service/network_store.h"
#include "shared/port/kv_store.h"
#include "shared/port/scheduler.h"

namespace network {

// How a join the user started ended.
enum class JoinResult { connected, wrong_password, failed };

// The network slice's public face: scan, join, retry with backoff, the saved networks (`network` / `wifi`).
// Runs on the main loop only.
//
// Auto-join (at start and after a drop): rounds of one scan each; a round tries the saved networks the scan found,
// strongest first (make_join_order); when the round ends without a link, the next one starts after the backoff
// (1 s … 30 s). A saved network has joined before, so an auth failure in auto-join counts as any failed join (a router
// rebooting, a weak signal), and auto-join never stops by itself. A manual join (start_join, start_saved_join) ends
// auto-join and ends with one on_join_done: connected; wrong_password at the first auth failure; failed after
// kWifiAttemptLimit other failures (retried with the backoff meanwhile). After a wrong_password or failed join,
// auto-join starts again, so a change of network that fails goes back to a saved network.
class NetworkService {
 public:
  NetworkService(WifiRadio& radio, shared::KvStore& network_store, shared::Scheduler& scheduler);

  // Reads the saved networks and auto-joins when there are any. A store that cannot be read starts with none.
  void start();
  void start_scan();  // a scan already in flight answers this one too
  // Saved (moved to the front) only after WifiConnected. A join on its way (auto-join, a retry) is left first
  // (WifiRadio::stop_join), so on_join_done answers only for this join.
  void start_join(WifiCredentials credentials);
  void start_saved_join(std::string_view ssid);  // a saved network with its stored password; unknown ssid: nothing
  // Forgets a saved network at once; a failed write is returned (this run goes on without it). The network the device
  // is on (or joining): it leaves it (WifiRadio::stop_join), then auto-joins the other saved networks as after a drop;
  // none left: the link is no_credentials.
  shared::Result<void> erase_saved_network(std::string_view ssid);
  const WifiLink& get_link() const;
  bool has_credentials() const;       // at least one saved network
  std::string get_current_ssid() const;  // the network the device is connected to; empty when not connected
  std::vector<std::string> get_saved_ssids() const;  // newest first; never the passwords

  std::function<void(const WifiLink&)> on_link_changed;
  std::function<void(std::vector<AccessPoint>)> on_scan_done;  // already passed through make_network_list
  std::function<void(JoinResult)> on_join_done;

 private:
  void apply_scan(std::vector<AccessPoint> scanned);
  void apply_event(const WifiEvent& event);
  void apply_failed_join(bool was_connected);
  void finish_manual_join(JoinResult result);
  void start_auto_join(uint32_t failed_round_count);
  void start_auto_round();
  void start_next_auto_join();
  void stop_forgotten_join();
  void post_join_job(uint32_t delay_ms, std::function<void()> job);  // dropped when a newer join comes first

  WifiRadio& radio_;
  NetworkStore store_;
  shared::Scheduler& scheduler_;
  WifiLink link_;
  WifiCredentials credentials_;                // the network being joined or joined
  SavedNetworks saved_networks_;
  std::vector<WifiCredentials> join_queue_;    // the rest of this auto-join round
  bool is_auto_join_ = false;                  // false: a manual join (or nothing)
  bool is_manual_join_ = false;                // a user's join whose end is still to be reported
  bool is_scan_pending_ = false;               // the radio owes a scan answer
  bool is_round_scan_pending_ = false;         // that answer starts an auto-join round
  uint32_t failed_round_count_ = 0;
  uint32_t join_generation_ = 0;               // bumped by every join flow change; older pending jobs are dropped
};

}  // namespace network
