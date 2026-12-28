#pragma once
// The reminder and heads-up as Home Assistant notifications, and the stats sensors (REQUIREMENTS T5, T7; GLOSSARY
// "Notify action", "Stats sensors"). The app decides when to ask (app/service/ha_notices.h): this sends.
//
// A notice goes to the notify action as POST /api/services/notify/<name> {"message": the banner's text} (ruling R33),
// at most once per day per kind: the day of the last send that succeeded is kept in NVS `ha_notify` (day_reminder,
// day_heads_up), so a restart never sends it twice. Nothing is sent while Home Assistant is not connected, or for a
// notify action that is not `notify.<name>`. A failed send is tried again at the next ask a minute or more later
// (kNotifyRetryGapMs); one Home Assistant refused (remote_rejected, forbidden: a removed phone, say) waits 1, 2, 4 …
// up to 60 minutes, until a send succeeds. A connect ends the wait.
//
// The stats sensors go on every connect and after a change of what they say (a session's first set, a new training
// day or week, the weekly target, the clock set), POST /api/states/sensor.workout_last_session and sensor.workout_week,
// one at a time: the second only after the first's answer. Home Assistant answers 401 / 403 there to a user who is
// not an administrator (shared::Error::forbidden; its ban middleware may count each as a failed login): then no stats
// post again until a log-out (on_logged_out: another user may log in), is_stats_refused() says so and
// on_stats_refused is told once. The refusal is also kept in NVS `ha_notify` (kStatsRefusedKey: a hash of the saved
// login's URL and user name, never the names), so a restart with the same login posts nothing (no 401 per boot for
// the ban middleware to count); a log-out erases it, and another login's refusal never counts. Nothing here logs the
// notify action, the text, a token, a network name, the URL or the user name, and the HTTP client logs the notify
// post as /api/services/notify/<redacted> (home_assistant/model/http_log.h). Callbacks after the notifier is freed do
// nothing.
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "calendar/date.h"
#include "history/model/ha_stats.h"
#include "home_assistant/model/ha_session.h"
#include "home_assistant/port/ha_connection.h"
#include "reminder/model/reminder.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"

namespace reminder {

inline constexpr const char* kHaNotifyNamespace = "ha_notify";  // NVS
inline constexpr std::string_view kDayReminderKey = "day_reminder";
inline constexpr std::string_view kDayHeadsUpKey = "day_heads_up";
inline constexpr std::string_view kStatsRefusedKey = "stats_refused";  // the refused login's hash (16 hex digits)
inline constexpr int64_t kNotifyRetryGapMs = 60'000;  // uptime between a failed send and the next try
inline constexpr int64_t kNotifyRefusedGapMaxMs = 60 * 60'000;  // the longest wait after refused sends

// "2026-12-24", as the day keys hold it; and back (none for anything else).
std::string format_day(const calendar::Date& day);
std::optional<calendar::Date> parse_day(std::string_view text);

class HaNotifier {
 public:
  // store: NVS `ha_notify`. clock: its uptime spaces the retries. Each must outlive the notifier. get_login: the
  // saved Home Assistant login (HaService's URL and user name; an empty URL: none), whose stats refusal is kept; none
  // given, or no login: the refusal lasts the run only.
  HaNotifier(home_assistant::HaConnection& connection, shared::KvStore& store, const shared::Clock& clock,
             std::function<home_assistant::HaLogin()> get_login = {});
  ~HaNotifier();
  HaNotifier(const HaNotifier&) = delete;
  HaNotifier& operator=(const HaNotifier&) = delete;

  // The day's notice and the HOME banner's text for it: sent when connected, the action is `notify.<name>`, and this
  // kind has not been sent on `today` yet. Notice::none sends nothing.
  void on_notice(Notice notice, std::string text, calendar::Date today, std::optional<std::string> notify_action);
  // Home Assistant connected (the AppPorts::on_ha_status forward): the retry gap is over and both stats go again.
  void on_connected();
  // Logged out (the same forward): a new login may be another user, so the stats refusal ends, the kept one too.
  void on_logged_out();
  // The store changed, or a minute passed (a new week, the clock set): the stats that now say something else go (none
  // while not connected or refused).
  void on_session_changed();
  // Refused this run, or kept refused for the saved login.
  bool is_stats_refused() const;

  // The app's slots (AppController's HaNotices sets them). make_stats: both bodies now; empty: no stats.
  std::function<history::HaStats()> make_stats;
  std::function<void()> on_stats_refused;           // once, at the first 401 / 403 on a stats post
  std::function<void(std::string_view)> log;        // never the action, the text, a token or a network name

 private:
  struct Kind {
    std::string_view key;
    std::string_view name;  // for the log
    std::optional<int32_t> sent_day;  // day number of the last send that succeeded
    bool is_loaded = false;           // sent_day read from the store
    bool is_sending = false;
  };
  Kind& get_kind(Notice notice);
  void load(Kind& kind);
  void post_stats();  // the first stats body that changed, then (after its answer) the next
  std::string make_login_key() const;  // the saved login's hash; empty: no login
  const std::string& get_kept_refusal() const;  // kStatsRefusedKey's value, read once; empty: none
  void keep_refusal();
  void write_log(std::string_view line) const;

  home_assistant::HaConnection& connection_;
  shared::KvStore& store_;
  const shared::Clock& clock_;
  std::function<home_assistant::HaLogin()> get_login_;
  std::array<Kind, 2> kinds_{Kind{kDayReminderKey, "reminder", std::nullopt, false, false},
                              Kind{kDayHeadsUpKey, "heads-up", std::nullopt, false, false}};
  std::optional<int64_t> retry_at_ms_;  // uptime; after a failed send
  int32_t refused_count_ = 0;           // notify sends refused in a row: the wait doubles
  std::array<std::string, 2> posted_;   // the stats bodies posted since the connect (sent or on their way)
  bool is_stats_posting_ = false;       // a stats post on its way
  bool is_stats_asked_again_ = false;   // a change came meanwhile
  bool is_stats_refused_ = false;
  mutable std::optional<std::string> kept_refusal_;  // the store's kStatsRefusedKey; none: not read yet
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace reminder
