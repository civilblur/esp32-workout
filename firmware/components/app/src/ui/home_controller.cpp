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

// Everything the view says, as one text: an equal one is on show already.
std::string make_view_key(const history::ui::HomeView& view) {
  std::string key;
  const auto add = [&key](const std::string& word) { key += word + '\n'; };
  for (const std::string* word : {&view.week_value, &view.week_unit, &view.last_value, &view.last_unit}) add(*word);
  if (view.notice) add(view.notice->label + view.notice->text);
  for (const ui_kit::HeatGroup& group : view.heat_map.groups) {
    add(group.label);
    for (const ui_kit::HeatColumn& column : group.columns) {
      for (const ui_kit::HeatCell cell : column.cells) key += static_cast<char>('0' + static_cast<int>(cell));
      key += column.is_fulfilled ? 'f' : '-';
    }
  }
  if (view.card) {
    const history::ui::HomeCard& card = *view.card;
    for (const std::string* word : {&card.label, &card.routine_name, &card.variant_tag, &card.detail, &card.action}) {
      add(*word);
    }
    for (const auto group : card.primary) key += static_cast<char>('a' + static_cast<int>(group));
    key += '/';
    for (const auto group : card.secondary) key += static_cast<char>('a' + static_cast<int>(group));
    key += card.has_other ? 'o' : '-';
    key += card.is_action_enabled ? 'e' : '-';
  }
  return key;
}

}  // namespace

HomeController::HomeController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {
  // Posted: the write that changed the store may come from a widget's own event.
  ports_.training.on_changed = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    ports_.scheduler.post_job([this, alive] {
      if (!alive.expired()) refresh();
    });
  };
}

HomeController::~HomeController() {
  *alive_ = false;
  ports_.training.on_changed = {};
}

void HomeController::show(lv_obj_t* content) {
  content_ = content;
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
    history::ui::HomeView view = make_home_view(summary, next,
                                                reminder::get_reminder(last_day, summary.today, state.settings),
                                                ports_.training.get_status(), state);
    std::string key = make_view_key(view);
    // Only when it says something else: a rebuild takes a button from under a finger.
    if (is_forced || key != shown_key_) {
      shown_key_ = std::move(key);
      const std::weak_ptr<bool> alive = alive_;
      std::optional<journal::RecordId> routine_id;
      int32_t variant_index = -1;
      if (summary.running) {
        routine_id = summary.running->routine_id;
        variant_index = summary.running->variant_index;
      } else if (next) {
        routine_id = next->routine_id;
        variant_index = next->variant_index;
      }
      view.on_action = [this, alive, routine_id, variant_index] {
        if (!alive.expired() && routine_id) open_session(*routine_id, variant_index);
      };
      view.on_other = [this, alive] {
        if (!alive.expired()) open_other();
      };
      lv_obj_clean(content_);
      history::ui::fill_home(content_, view);
    }
  }

  std::string pill = make_pill_text(summary, state);
  if (pill != pill_text_) {
    pill_text_ = std::move(pill);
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
    if (routine.is_hidden || !suggestion::is_startable(state, routine)) continue;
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
  const history::HomeSummary summary =
      history::make_home_summary(ports_.training.get_state(), ports_.record_time());
  if (summary.running && summary.running->routine_id) {
    open_session(*summary.running->routine_id, summary.running->variant_index);
  }
}

void HomeController::open_session(const journal::RecordId& routine_id, int32_t variant_index) {
  const routines::Routine* routine = ports_.training.get_state().find_routine(routine_id);
  if (routine == nullptr) return;
  if (ports_.log) {
    const std::string tag = routines::get_variant_tag(*routine, variant_index);
    ports_.log("app: open session " + routine->short_name + (tag.empty() ? "" : " " + tag));
  }
  // Last: the session screen takes HOME's place.
  if (hooks_.open_session) hooks_.open_session(routine_id, variant_index);
}

}  // namespace app::ui
