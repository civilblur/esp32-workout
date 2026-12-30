#pragma once
// The rest alarm at the running session's rest end, whatever screen shows (ruling R56; GLOSSARY "Alert wake", "Rest
// alarm on Home Assistant", "Alarm stops after"): the rest's end is worked out from the training state
// (app/model/running_rest.h: the session record's rest end, so +1 MIN here or on the web moves it) at every store
// change, a pulled version included, and a scheduler job waits for it (the end again at the job: +1 MIN moved it, a
// set cut it short). At the end, once per rest: the alert wake for Alarm stops after (5, 10 or 30
// s) and the rest alarm on Home Assistant (home_assistant::RestAlarmSender), but not after a routine's last
// planned set (RunningRest::has_next: it would name a set the routine doesn't have). A rest cut short (a set logged,
// the session over) never ends; one that ended more than home_assistant::kRestAlarmLateMs before it was seen (a
// restart, the clock set) gets nothing. AppController holds one from the first HOME; the session screen no longer
// sends.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "display/service/screen_service.h"
#include "history/model/training_state.h"
#include "session/model/live_state.h"
#include "home_assistant/service/rest_alarm_sender.h"
#include "journal/model/record_time.h"
#include "shared/port/scheduler.h"

namespace app {

struct RestAlarmWatchPorts {
  std::function<const history::TrainingState&()> get_state;
  // The shown live state (app::ShownLiveState); none: the board's own decision.
  std::function<session::LiveState(int64_t now_ms)> get_live;
  shared::Scheduler& scheduler;
  std::function<journal::RecordTime()> record_time;
  display::ScreenControl& screen;
  home_assistant::RestAlarmSender* sender = nullptr;  // none: the alert wake only (a safe start has no watch at all)
  std::function<void(std::string_view)> log = {};
};

class RestAlarmWatch {
 public:
  explicit RestAlarmWatch(RestAlarmWatchPorts ports);
  ~RestAlarmWatch();
  RestAlarmWatch(const RestAlarmWatch&) = delete;
  RestAlarmWatch& operator=(const RestAlarmWatch&) = delete;

  // At start and at every store change (a set, +1 MIN's session version, a pulled one): the running rest's end again.
  void refresh();

 private:
  void check();

  RestAlarmWatchPorts ports_;
  std::string fired_key_;  // the rest whose end was last seen ("<set id> <end ms>")
  uint32_t generation_ = 0;  // a job posted before the latest refresh does nothing
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace app
