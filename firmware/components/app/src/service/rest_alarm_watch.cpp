// RestAlarmWatch: see app/service/rest_alarm_watch.h.
#include "app/service/rest_alarm_watch.h"

#include <algorithm>
#include <utility>

#include "app/model/running_rest.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/model/rest_alarm.h"

namespace app {
namespace {

constexpr int64_t kLongestWaitMs = 60'000;  // a wait longer than this checks again then (the clock may be set)

}  // namespace

RestAlarmWatch::RestAlarmWatch(RestAlarmWatchPorts ports) : ports_(std::move(ports)) {}

RestAlarmWatch::~RestAlarmWatch() { *alive_ = false; }

void RestAlarmWatch::refresh() {
  ++generation_;
  check();
}

void RestAlarmWatch::check() {
  const history::TrainingState& state = ports_.get_state();
  const int64_t now_ms = ports_.record_time().unix_ms;
  std::optional<RestExtra> extra;
  if (const auto stored = ports_.store.read_string(kRestExtraKey)) extra = parse_rest_extra(*stored);
  const std::optional<RunningRest> rest = find_running_rest(state, now_ms, extra);
  if (!rest) return;
  const std::string key = rest->set_id.to_hex() + " " + std::to_string(rest->ends_at_ms);
  if (key == fired_key_) return;
  if (now_ms < rest->ends_at_ms) {
    const int64_t wait_ms = std::min(rest->ends_at_ms - now_ms, kLongestWaitMs);
    ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms),
                                      [this, alive = std::weak_ptr<bool>(alive_), generation = generation_] {
                                        if (!alive.expired() && generation == generation_) check();
                                      });
    return;
  }
  fired_key_ = key;
  const int64_t late_ms = now_ms - rest->ends_at_ms;
  if (late_ms > home_assistant::kRestAlarmLateMs) return;  // seen too late: a restart, the clock set
  const int32_t stop_s = state.settings.rest_alarm_stop_s;
  ports_.screen.start_alert_wake(stop_s == history::kRestAlarmStopNever ? display::kAlertUntilTouch
                                                                         : int64_t{stop_s} * 1000);
  if (ports_.log) ports_.log("rest alarm: the rest ran out");
  // Past the routine's last planned set, the speaker or the phone would name a set the routine doesn't have.
  if (ports_.sender == nullptr || !rest->has_next) return;
  ports_.sender->on_rest_over(key, late_ms, home_assistant::read_ha_settings(state.ha_settings),
                              home_assistant::make_rest_alarm_message(rest->exercise_name, rest->set_number), stop_s);
}

}  // namespace app
