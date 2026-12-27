#pragma once
// When the device asks reminder::HaNotifier to send (ruling R34): the day's notice does not wait for HOME to show.
// HaNotices works out the day's notice as HOME does (reminder::get_reminder over the training days, the banner's
// text from the copy table) and hands it to the notifier with the notify action of the ha_settings record: at start,
// when Home Assistant connects, at every store change and every wall-clock minute (so a new day, the end of the sleep
// hours and a retry come within a minute). While the sleep schedule's off hours last it waits, as the banner's alert
// wake does (GLOSSARY "Alert wake"); with the clock not set it waits too. At every store change and every minute the
// notifier hears of it for the stats sensors (a new week, the clock set: no store change; it posts only a body that
// changed). AppController holds one from the first HOME (the screen's settings are read by then).
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "history/model/training_state.h"
#include "home_assistant/port/ha_connection.h"
#include "journal/model/record_time.h"
#include "reminder/service/ha_notifier.h"
#include "shared/port/scheduler.h"

namespace app {

struct HaNoticesPorts {
  std::function<const history::TrainingState&()> get_state;
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;
  std::function<bool()> is_sleep_hours;                          // the sleep schedule's off hours now
  std::function<std::optional<std::string>()> get_notify_action;  // the ha_settings record's
  std::function<void()> on_stats_refused = {};                    // the Home Assistant page says so
  std::function<void(std::string_view)> log = {};
};

class HaNotices {
 public:
  HaNotices(HaNoticesPorts ports, reminder::HaNotifier& notifier);
  ~HaNotices();  // gives the notifier's slots back
  HaNotices(const HaNotices&) = delete;
  HaNotices& operator=(const HaNotices&) = delete;

  void start();                                       // the notifier's slots, the stats, the day's notice, the ticks
  void refresh();                                     // a store change
  void on_ha_status(home_assistant::HaStatus status);  // after the AppPorts::on_ha_status forward

 private:
  void ask();  // the day's notice to the notifier, unless it waits
  void post_tick();

  HaNoticesPorts ports_;
  reminder::HaNotifier& notifier_;
  uint32_t tick_ = 0;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace app
