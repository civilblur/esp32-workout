// HomeController: see home_controller.h.
#include "home_controller.h"

#include <algorithm>
#include <utility>

#include "app/ui/home_view_copy.h"
#include "copy/copy.h"
#include "history/model/training_days.h"
#include "reminder/model/reminder.h"
#include "suggestion/model/suggestion.h"

namespace app::ui {
namespace {

constexpr int64_t kMinuteMs = 60'000;

}  // namespace

HomeController::HomeController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), screen_control_(ports.screen), hooks_(std::move(hooks)) {}

HomeController::~HomeController() { *alive_ = false; }

void HomeController::show(lv_obj_t* content) {
  content_ = content;
  shown_notice_.reset();  // shown by a tap: nothing to wake
  update(true);
}

void HomeController::refresh() { update(false); }

void HomeController::update(bool is_forced) {
  const journal::RecordTime now = ports_.record_time();
  const history::TrainingState& state = ports_.training.get_state();
  const history::HomeSummary summary = history::make_home_summary(state, now);

  if (content_ != nullptr) {
    const auto next = suggestion::suggest_next(state, now.unix_ms);
    const std::vector<int32_t> days = history::get_training_days(state);
    const std::optional<calendar::Date> last_day =
        days.empty() ? std::nullopt : std::optional(calendar::from_day_number(days.back()));
    const reminder::ReminderView reminder = reminder::get_reminder(last_day, summary.today, state.settings);
    // A reminder or heads-up banner that comes up by itself (a new day) is an alert wake, outside the sleep hours only
    // (design spec "Reminder").
    if (shown_notice_ && *shown_notice_ == reminder::Notice::none && reminder.notice != reminder::Notice::none &&
        !screen_control_.is_sleep_hours()) {
      screen_control_.start_alert_wake(display::kWakeWindowMs);  // a banner: 30 s
    }
    shown_notice_ = reminder.notice;
    history::ui::HomeView view = make_home_view(summary, next, reminder, ports_.training.get_status(), state);
    std::string key = get_home_view_key(view);
    // Only when it says something else: a rebuild takes a button from under a finger.
    if (is_forced || key != shown_key_) {
      shown_key_ = std::move(key);
      const std::weak_ptr<bool> alive = alive_;
      const std::optional<journal::RecordId> routine_id = view.card ? view.card->routine_id : std::nullopt;
      const int32_t variant_index = view.card ? view.card->variant_index : -1;
      shown_routine_ = routine_id;
      view.on_action = [this, alive, routine_id, variant_index, is_running = summary.running.has_value()] {
        if (alive.expired()) return;
        if (is_running) return open_running_session();  // also when its routine is gone
        if (routine_id) open_session(*routine_id, variant_index);
      };
      view.on_other = [this, alive] {
        if (!alive.expired()) open_other();
      };
      lv_obj_clean(content_);
      history::ui::fill_home(content_, view);
    }
  }

  std::string pill = make_pill_text(summary, state);
  const bool can_open = can_open_running(summary, state);
  if (pill != pill_text_ || can_open != can_open_pill_) {
    pill_text_ = std::move(pill);
    can_open_pill_ = can_open;
    if (hooks_.on_pill_changed) hooks_.on_pill_changed();
  }
  post_tick(summary, now.unix_ms);
}

// The next moment HOME can say something else by itself: the minute (local midnight is one), or the running session's
// end.
void HomeController::post_tick(const history::HomeSummary& summary, int64_t now_ms) {
  int64_t wait_ms = kMinuteMs - now_ms % kMinuteMs;
  if (summary.running) wait_ms = std::min(wait_ms, std::max<int64_t>(summary.running->ends_at_ms - now_ms, 1));
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms),
                                    [this, alive = std::weak_ptr<bool>(alive_), tick = ++tick_] {
                                      if (!alive.expired() && tick == tick_) refresh();
                                    });
}

void HomeController::open_other() {
  if (content_ == nullptr) return;
  const history::TrainingState& state = ports_.training.get_state();
  std::vector<history::ui::RoutineRow> rows;
  std::vector<std::pair<journal::RecordId, int32_t>> picks;
  for (const routines::Routine& routine : state.routines) {
    // The bar's own routine is no other one.
    if (routine.is_hidden || routine.id == shown_routine_ || !suggestion::is_startable(state, routine)) continue;
    const int32_t variant = suggestion::get_next_variant(state, routine);
    rows.push_back({routine.name, routines::get_variant_tag(routine, variant)});
    picks.emplace_back(routine.id, variant);
  }
  const std::weak_ptr<bool> alive = alive_;
  layer_ = history::ui::open_other_routines(
      lv_obj_get_screen(content_), copy::get_copy(copy::CopyId::other_routine, copy::Language::en), rows,
      [this, alive, picks](int32_t index) {
        if (alive.expired()) return;
        const auto [routine_id, variant] = picks[static_cast<size_t>(index)];
        ui_kit::close_layer(layer_);
        open_session(routine_id, variant);
      });
}

void HomeController::open_running_session() {
  const history::TrainingState& state = ports_.training.get_state();
  const history::HomeSummary summary = history::make_home_summary(state, ports_.record_time());
  if (summary.running && can_open_running(summary, state)) {
    open_session(summary.running->routine_id, summary.running->variant_index);
  }
}

void HomeController::open_session(const std::optional<journal::RecordId>& routine_id, int32_t variant_index) {
  const routines::Routine* routine = routine_id ? ports_.training.get_state().find_routine(*routine_id) : nullptr;
  if (ports_.log) {
    const std::string tag = routine != nullptr ? routines::get_variant_tag(*routine, variant_index) : "";
    // Without its routine: the running session's logged exercises.
    ports_.log("app: open session " + (routine != nullptr ? routine->short_name : std::string("(logged)")) +
               (tag.empty() ? "" : " " + tag));
  }
  // Last: the session screen takes HOME's place.
  if (hooks_.open_session) hooks_.open_session(routine_id, variant_index);
}

}  // namespace app::ui
