// HaNotices: see app/service/ha_notices.h.
#include "app/service/ha_notices.h"

#include <utility>
#include <vector>

#include "app/ui/home_view_copy.h"
#include "copy/copy.h"
#include "history/model/ha_stats.h"
#include "history/model/training_days.h"
#include "local_time/model/stockholm_time.h"
#include "reminder/model/reminder.h"

namespace app {
namespace {

constexpr int64_t kMinuteMs = 60'000;

}  // namespace

HaNotices::HaNotices(HaNoticesPorts ports, reminder::HaNotifier& notifier)
    : ports_(std::move(ports)), notifier_(notifier) {}

HaNotices::~HaNotices() {
  *alive_ = false;
  notifier_.make_stats = {};
  notifier_.on_stats_refused = {};
  notifier_.log = {};
}

void HaNotices::start() {
  notifier_.make_stats = [this] {
    return history::make_ha_stats(ports_.get_state(), ports_.record_time(),
                                  copy::get_copy(copy::CopyId::ha_sensor_last_session, copy::Language::en),
                                  copy::get_copy(copy::CopyId::ha_sensor_week, copy::Language::en));
  };
  notifier_.on_stats_refused = ports_.on_stats_refused;
  notifier_.log = ports_.log;
  notifier_.on_session_changed();  // connected before the first HOME: the stats waited for make_stats
  ask();
  post_tick();
}

void HaNotices::refresh() {
  notifier_.on_session_changed();
  ask();
}

void HaNotices::on_ha_status(home_assistant::HaStatus status) {
  if (status == home_assistant::HaStatus::connected) ask();
}

// As HOME's banner (home_controller.cpp): the last training day, today in Stockholm, the training settings.
void HaNotices::ask() {
  const journal::RecordTime now = ports_.record_time();
  if (now.is_approximate) return;  // no day to go by
  if (ports_.is_sleep_hours && ports_.is_sleep_hours()) return;  // the next tick after the sleep hours asks
  const history::TrainingState& state = ports_.get_state();
  const std::vector<int32_t> days = history::get_training_days(state);
  const std::optional<calendar::Date> last_day =
      days.empty() ? std::nullopt : std::optional(calendar::from_day_number(days.back()));
  const calendar::Date today = local_time::to_stockholm(now.unix_ms / 1000).date;
  const reminder::ReminderView view = reminder::get_reminder(last_day, today, state.settings);
  if (view.notice == reminder::Notice::none) return;
  notifier_.on_notice(view.notice, ui::make_reminder_line(view), today, ports_.get_notify_action());
}

// On every wall-clock minute (local midnight is one; so is the end of the sleep hours).
void HaNotices::post_tick() {
  const int64_t now_ms = ports_.record_time().unix_ms;
  const int64_t wait_ms = kMinuteMs - (now_ms % kMinuteMs + kMinuteMs) % kMinuteMs;
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms),
                                    [this, alive = std::weak_ptr<bool>(alive_), tick = ++tick_] {
                                      if (alive.expired() || tick != tick_) return;
                                      // A new week, or the clock set (no store change): the week sensor follows.
                                      notifier_.on_session_changed();
                                      ask();
                                      post_tick();
                                    });
}

}  // namespace app
