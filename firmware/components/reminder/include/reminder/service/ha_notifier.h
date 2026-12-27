#pragma once
// The reminder and heads-up as Home Assistant notifications, and the stats sensors (REQUIREMENTS T5, T7; GLOSSARY
// "Notify action", "Stats sensors"). The app decides when to ask (app/service/ha_notices.h): this sends.
//
// A notice goes to the notify action as POST /api/services/notify/<name> {"message": the banner's text} (ruling R33),
// at most once per day per kind: the day of the last send that succeeded is kept in NVS `ha_notify` (day_reminder,
// day_heads_up), so a restart never sends it twice. Nothing is sent while Home Assistant is not connected, or for a
// notify action that is not `notify.<name>`. A failed send is tried again at the next ask a minute or more later
// (kNotifyRetryGapMs); a connect asks at once.
//
// The stats sensors go on every connect and after a change of what they say (a session's first set, a new training
// day, the weekly target), POST /api/states/sensor.workout_last_session and sensor.workout_week. Home Assistant
// answers 401 / 403 there to a user who is not an administrator (shared::Error::forbidden): then no stats post again
// this run, is_stats_refused() says so and on_stats_refused is told once. Nothing here logs the notify action, the
// text, a token or a network name, and the HTTP client logs the notify post as /api/services/notify/<redacted>
// (home_assistant/model/http_log.h). Callbacks after the notifier is freed do nothing.
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "calendar/date.h"
#include "history/model/ha_stats.h"
#include "home_assistant/port/ha_connection.h"
#include "reminder/model/reminder.h"
#include "shared/port/clock.h"
#include "shared/port/kv_store.h"

namespace reminder {

inline constexpr const char* kHaNotifyNamespace = "ha_notify";  // NVS
inline constexpr std::string_view kDayReminderKey = "day_reminder";
inline constexpr std::string_view kDayHeadsUpKey = "day_heads_up";
inline constexpr int64_t kNotifyRetryGapMs = 60'000;  // uptime between a failed send and the next try

// "mobile_app_phone" for "notify.mobile_app_phone"; empty for none, another domain, or a name with anything but
// a-z, 0-9 and _ (it goes into the URL's path).
std::string get_notify_service(const std::optional<std::string>& notify_action);

// {"message":"Train today"}, the text JSON-escaped. Empty when memory ran out.
std::string encode_notify_body(std::string_view text);

// "2026-12-24", as the day keys hold it; and back (none for anything else).
std::string format_day(const calendar::Date& day);
std::optional<calendar::Date> parse_day(std::string_view text);

class HaNotifier {
 public:
  // store: NVS `ha_notify`. clock: its uptime spaces the retries. Each must outlive the notifier.
  HaNotifier(home_assistant::HaConnection& connection, shared::KvStore& store, const shared::Clock& clock);
  ~HaNotifier();
  HaNotifier(const HaNotifier&) = delete;
  HaNotifier& operator=(const HaNotifier&) = delete;

  // The day's notice and the HOME banner's text for it: sent when connected, the action is `notify.<name>`, and this
  // kind has not been sent on `today` yet. Notice::none sends nothing.
  void on_notice(Notice notice, std::string text, calendar::Date today, std::optional<std::string> notify_action);
  // Home Assistant connected (the AppPorts::on_ha_status forward): the retry gap is over and both stats go again.
  void on_connected();
  // The store changed: the stats that now say something else go (none while not connected or refused).
  void on_session_changed();
  bool is_stats_refused() const { return is_stats_refused_; }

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
  void post_stats();
  void post_stat(size_t index, std::string_view path, const std::optional<std::string>& body);
  void write_log(std::string_view line) const;

  home_assistant::HaConnection& connection_;
  shared::KvStore& store_;
  const shared::Clock& clock_;
  std::array<Kind, 2> kinds_{Kind{kDayReminderKey, "reminder", std::nullopt, false, false},
                              Kind{kDayHeadsUpKey, "heads-up", std::nullopt, false, false}};
  std::optional<int64_t> retry_at_ms_;  // uptime; after a failed send
  std::array<std::string, 2> posted_;   // the stats bodies posted since the connect (sent or on their way)
  bool is_stats_refused_ = false;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace reminder
