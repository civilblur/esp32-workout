#pragma once
// The stats sensors in Home Assistant (REQUIREMENTS T7; GLOSSARY "Stats sensors"). The app decides when to ask
// (app/service/ha_stats_watch.h): this sends. The reminder and heads-up are no longer sent to Home Assistant (owner
// 2026-12-28: the board's reminder takeover instead, reminder/model/takeover.h); the notify action is the rest alarm's.
//
// The stats sensors go on every connect and after a change of what they say (a session's first set, a new training
// day or week, the weekly target, the clock set), POST /api/states/sensor.workout_last_session and sensor.workout_week,
// one at a time: the second only after the first's answer. Home Assistant answers 401 / 403 there to a user who is
// not an administrator (shared::Error::forbidden; its ban middleware may count each as a failed login): then no stats
// post again until a log-out (on_logged_out: another user may log in), is_stats_refused() says so and
// on_stats_refused is told once. The refusal is also kept in NVS `ha_notify` (kStatsRefusedKey: a hash of the saved
// login's URL and user name, never the names), so a restart with the same login posts nothing (no 401 per boot for
// the ban middleware to count); a log-out erases it, and another login's refusal never counts. Nothing here logs a
// token, a network name, the URL or the user name. Callbacks after the sender is freed do nothing.
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "history/model/ha_stats.h"
#include "home_assistant/model/ha_session.h"
#include "home_assistant/port/ha_connection.h"
#include "shared/port/kv_store.h"

namespace reminder {

// NVS. The name from when the reminder's notifications were kept here too: a board's kept refusal stays (the old
// day_reminder and day_heads_up keys are never read again, and never erased).
inline constexpr const char* kHaStatsNamespace = "ha_notify";
inline constexpr std::string_view kStatsRefusedKey = "stats_refused";  // the refused login's hash (16 hex digits)

class HaStatsSender {
 public:
  // store: NVS `ha_notify`; it must outlive the sender. get_login: the saved Home Assistant login (HaService's URL and
  // user name; an empty URL: none), whose stats refusal is kept; none given, or no login: the refusal lasts the run
  // only.
  HaStatsSender(home_assistant::HaConnection& connection, shared::KvStore& store,
                std::function<home_assistant::HaLogin()> get_login = {});
  ~HaStatsSender();
  HaStatsSender(const HaStatsSender&) = delete;
  HaStatsSender& operator=(const HaStatsSender&) = delete;

  // Home Assistant connected (the AppPorts::on_ha_status forward): both stats go again.
  void on_connected();
  // Logged out (the same forward): a new login may be another user, so the stats refusal ends, the kept one too.
  void on_logged_out();
  // The store changed, or a minute passed (a new week, the clock set): the stats that now say something else go (none
  // while not connected or refused).
  void on_session_changed();
  // Refused this run, or kept refused for the saved login.
  bool is_stats_refused() const;

  // The app's slots (AppController's HaStatsWatch sets them). make_stats: both bodies now; empty: no stats.
  std::function<history::HaStats()> make_stats;
  std::function<void()> on_stats_refused;           // once, at the first 401 / 403 on a stats post
  std::function<void(std::string_view)> log;        // never a token or a network name

 private:
  void post_stats();  // the first stats body that changed, then (after its answer) the next
  std::string make_login_key() const;  // the saved login's hash; empty: no login
  const std::string& get_kept_refusal() const;  // kStatsRefusedKey's value, read once; empty: none
  void keep_refusal();
  void write_log(std::string_view line) const;

  home_assistant::HaConnection& connection_;
  shared::KvStore& store_;
  std::function<home_assistant::HaLogin()> get_login_;
  std::array<std::string, 2> posted_;   // the stats bodies posted since the connect (sent or on their way)
  bool is_stats_posting_ = false;       // a stats post on its way
  bool is_stats_asked_again_ = false;   // a change came meanwhile
  bool is_stats_refused_ = false;
  mutable std::optional<std::string> kept_refusal_;  // the store's kStatsRefusedKey; none: not read yet
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace reminder
