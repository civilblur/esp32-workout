// ReminderTakeover: see app/service/reminder_takeover.h.
#include "app/service/reminder_takeover.h"

#include <utility>
#include <vector>

#include "history/model/home_summary.h"
#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"

namespace app {
namespace {

constexpr int64_t kMinuteMs = 60'000;

const char* get_name(reminder::Notice notice) { return notice == reminder::Notice::reminder ? "reminder" : "heads-up"; }

}  // namespace

ReminderTakeover::ReminderTakeover(ReminderTakeoverPorts ports) : ports_(std::move(ports)) {}

ReminderTakeover::~ReminderTakeover() { *alive_ = false; }

void ReminderTakeover::start() {
  update();
  post_tick();
}

void ReminderTakeover::refresh() { update(); }

const std::optional<reminder::Dismissal>& ReminderTakeover::get_dismissed() {
  if (!is_dismissed_read_) {
    is_dismissed_read_ = true;
    const shared::Result<std::string> stored = ports_.store.read_string(reminder::kDismissedKey);
    if (stored) dismissed_ = reminder::decode_dismissal(*stored);
  }
  return dismissed_;
}

// As HOME's notice (home_controller.cpp): the last training day, today in Stockholm, the training settings.
void ReminderTakeover::update() {
  const journal::RecordTime now = ports_.record_time();
  const history::TrainingState& state = ports_.get_state();
  reminder::TakeoverInput input;
  if (!now.is_approximate) {
    const calendar::Date today = local_time::to_stockholm(now.unix_ms / 1000).date;
    const std::vector<int32_t> days = history::get_training_days(state);
    const std::optional<calendar::Date> last_day =
        days.empty() ? std::nullopt : std::optional(calendar::from_day_number(days.back()));
    input.view = reminder::get_reminder(last_day, today, state.settings);
    input.today = calendar::to_day_number(today);
    input.is_session_active = history::make_home_summary(state, now).running.has_value();
  }
  input.dismissed = get_dismissed();
  input.is_sleep_hours = ports_.screen.is_sleep_hours();
  input.is_session_active =
      input.is_session_active || (ports_.is_session_screen_up && ports_.is_session_screen_up());
  const reminder::Notice notice = reminder::get_takeover_notice(input);

  if (notice == reminder::Notice::none) {
    if (shown_ == reminder::Notice::none) return;
    shown_ = reminder::Notice::none;
    if (ports_.hide) ports_.hide();
    if (ports_.log) ports_.log("reminder takeover: gone");
    return;
  }
  if (notice == shown_ && input.view.days_since == shown_days_ && *input.today == shown_day_) return;
  const bool is_new = notice != shown_;
  shown_ = notice;
  shown_day_ = *input.today;
  shown_days_ = input.view.days_since;
  if (ports_.show) ports_.show(input.view);
  if (!is_new) return;
  // Presence wins: an empty room stays dark, the takeover waits there for whoever comes back.
  const bool is_vacant = ports_.is_vacant && ports_.is_vacant();
  if (!is_vacant) ports_.screen.start_alert_wake(display::kAlertUntilTouch);
  if (ports_.log) {
    ports_.log(std::string("reminder takeover: ") + get_name(notice) + (is_vacant ? ", the room empty: no wake" : ""));
  }
}

void ReminderTakeover::dismiss() {
  if (shown_ == reminder::Notice::none) return;
  const reminder::Dismissal dismissal{shown_day_, shown_};
  const reminder::Notice notice = shown_;
  dismissed_ = dismissal;  // kept for the run whatever the write does
  is_dismissed_read_ = true;
  shown_ = reminder::Notice::none;
  if (ports_.hide) ports_.hide();
  const bool is_saved = ports_.store.write_string(reminder::kDismissedKey, reminder::encode_dismissal(dismissal))
                            .has_value();
  if (ports_.log) {
    ports_.log(std::string("reminder takeover: ") + get_name(notice) + " dismissed" +
               (is_saved ? "" : ", not saved"));
  }
}

// On every wall-clock minute: local midnight, the end of the sleep hours and a running session's end are on one.
void ReminderTakeover::post_tick() {
  const int64_t now_ms = ports_.record_time().unix_ms;
  const int64_t wait_ms = kMinuteMs - (now_ms % kMinuteMs + kMinuteMs) % kMinuteMs;
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms),
                                    [this, alive = std::weak_ptr<bool>(alive_), tick = ++tick_] {
                                      if (alive.expired() || tick != tick_) return;
                                      update();
                                      post_tick();
                                    });
}

}  // namespace app
