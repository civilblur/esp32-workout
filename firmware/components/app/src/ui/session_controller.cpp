// SessionController: see session_controller.h.
#include "session_controller.h"

#include <algorithm>
#include <ranges>
#include <string_view>
#include <utility>

#include "app/model/running_rest.h"
#include "app/service/shown_live_state.h"
#include "app/ui/exercise_edit_view_copy.h"
#include "exercises/ui/how_to_layer.h"
#include "home_assistant/ui/ha_settings_views.h"
#include "media/ui/music_screen.h"
#include "routines/model/routine.h"
#include "session/model/dumbbell_load.h"
#include "session/model/rest_timer.h"
#include "session/model/session_rules.h"
#include "session/ui/session_screen.h"
#include "trigger/model/trigger_record.h"
#include "trigger/ui/trigger_views.h"
#include "ui_kit/widgets.h"

namespace app::ui {
namespace {

constexpr uint32_t kRestTickMs = 1000;
constexpr uint32_t kWritePollMs = 100;

}  // namespace

SessionController::SessionController(const AppPorts& ports, const HaSettingsController& ha_settings,
                                     const std::optional<journal::RecordId>& routine_id, int32_t variant_index,
                                     int64_t hold_off_until_ms, Hooks hooks)
    : ports_(ports),
      ha_settings_(ha_settings),
      screen_control_(ports.screen),
      routine_id_(routine_id),
      variant_index_(variant_index),
      hold_off_until_ms_(hold_off_until_ms),
      hooks_(std::move(hooks)),
      media_hold_(ports.media),
      taps_(ports.triggers, ports.home_assistant, ports.scheduler, [this] { update_media(); }),
      rest_minute_(ports.training) {}

SessionController::~SessionController() {
  *alive_ = false;
  if (is_keeping_screen_on_) screen_control_.set_kept_on(false);
}

void SessionController::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

bool SessionController::open() {
  const Now now = read();
  if (now.items.empty()) return false;
  // The first exercise with sets left.
  const auto open_item = std::ranges::find_if(now.items, [](const Item& item) { return item.done < item.entry.sets; });
  selected_ = (open_item != now.items.end() ? *open_item : now.items.front()).exercise->id;
  follow_.seed(get_live(now));  // what is shown now was seen: opening moves nothing
  const int64_t left_ms = hold_off_until_ms_ - ports_.wall_clock.get_uptime_ms();
  if (left_ms > 0) hold_off(left_ms);
  screen_ = session::ui::open_session_screen(make_view(now));
  lv_obj_add_event_cb(
      screen_,
      [](lv_event_t* event) {
        auto* held = static_cast<std::pair<std::weak_ptr<bool>, SessionController*>*>(lv_event_get_user_data(event));
        if (!held->first.expired()) held->second->screen_ = nullptr;
        delete held;
      },
      LV_EVENT_DELETE, new std::pair<std::weak_ptr<bool>, SessionController*>(alive_, this));
  add_media_bar();
  // GLOSSARY "Kept on": while this screen shows, the screen neither sleeps, times out nor dims (a rest is never cut
  // short by a dark screen). ‹ HOME lets go.
  is_keeping_screen_on_ = true;
  screen_control_.set_kept_on(true);
  update();  // posts the tick
  return true;
}

void SessionController::add_media_bar() {
  media::ui::MediaActions actions = make_media_actions(ports_.media);
  // Posted, as MUSIC's: the button is the one tapped, by id (a store change before the job may move the others).
  actions.on_bar_trigger = [this, alive = std::weak_ptr<bool>(alive_)](size_t index) {
    if (alive.expired() || index >= bar_buttons_.size()) return;
    ports_.scheduler.post_job([this, alive, id = bar_buttons_[index].id] {
      if (!alive.expired()) tap_bar_trigger(id);
    });
  };
  media_bar_ = media::ui::make_media_bar(session::ui::get_media_slot(screen_), make_media_view(),
                                         make_bar_triggers_view(), std::move(actions));
  const std::weak_ptr<bool> alive = alive_;
  media_hold_.take(
      [this, alive] {
        if (!alive.expired()) update_media();
      },
      [this, alive](int32_t) {
        // The position alone, each second while playing: no record read for it.
        if (!alive.expired() && screen_ != nullptr) {
          media::ui::update_media_bar_position(media_bar_, media::ui::make_media_view(ports_.media.get_state()));
        }
      });
}

media::ui::MediaView SessionController::make_media_view() const {
  // As MUSIC: a pick not saved yet too.
  const bool has_player = home_assistant::has_media_player(ha_settings_.get_settings());
  return media::ui::make_media_view(ports_.media.get_state(),
                                    home_assistant::to_media_off(ports_.home_assistant.get_status(), has_player));
}

media::ui::BarTriggersView SessionController::make_bar_triggers_view() {
  const std::optional<trigger::TriggerButton> workout_music = trigger::find_workout_music(ports_.training.get_state());
  const std::optional<journal::RecordId> workout_music_id =
      workout_music ? std::optional(workout_music->id) : std::nullopt;
  bar_buttons_ = trigger::ui::get_bar_buttons(ha_settings_.get_triggers(), workout_music_id);
  return trigger::ui::make_bar_triggers_view(bar_buttons_, workout_music_id, taps_.get_states(),
                                             ports_.home_assistant.get_status());
}

void SessionController::tap_bar_trigger(const journal::RecordId& id) {
  if (screen_ == nullptr) return;
  const auto button = std::ranges::find_if(bar_buttons_, [&id](const trigger::TriggerButton& shown) {
    return shown.id == id;
  });
  if (button == bar_buttons_.end()) return;  // gone meanwhile
  const std::optional<trigger::TriggerButton> workout_music = trigger::find_workout_music(ports_.training.get_state());
  log(workout_music && workout_music->id == id ? "session: workout music tapped" : "session: trigger tapped");
  taps_.tap(*button);
}

void SessionController::update_media() {
  // The bar goes with the screen.
  if (screen_ == nullptr) return;
  media::ui::update_media_bar(media_bar_, make_media_view(), make_bar_triggers_view());
}

SessionController::Now SessionController::read() const {
  Now now;
  now.time = ports_.record_time();
  const history::TrainingState& state = ports_.training.get_state();
  now.routine = routine_id_ ? state.find_routine(*routine_id_) : nullptr;
  // The shown live state's session, when it is this routine's (it ends at the shown ends_at_ms): its twins' sets count
  // with it. Not HOME's whole summary: this runs at every tap and every second of a rest.
  const session::LiveState live = get_live(now);
  const session::LiveState::Session* shown = find_screen_session(live, routine_id_);
  std::vector<journal::RecordId> group;
  if (shown != nullptr) {
    now.session_id = shown->id;
    group.push_back(shown->id);
    group.insert(group.end(), shown->twins.begin(), shown->twins.end());
  }
  const auto is_in_group = [&group](const journal::RecordId& id) { return std::ranges::find(group, id) != group.end(); };
  const auto add_item = [&](const exercises::Exercise* exercise, const routines::RoutineEntry& entry, bool is_variant) {
    // A deleted exercise is offered no more; the sets it has still count.
    if (exercise == nullptr || exercise->is_hidden) return;
    int32_t done = 0;
    for (const journal::RecordId& id : group) done += session::count_sets_done(state.sets, id, exercise->id);
    now.items.push_back({exercise, entry, is_variant, done});
  };
  if (now.routine != nullptr) {
    for (const routines::SessionItem& item : routines::get_session_items(*now.routine, variant_index_)) {
      add_item(state.find_exercise(item.entry.exercise_id), item.entry, item.is_variant);
    }
  }
  // The routine gone (or not here yet) or emptied: what the running session logged, at each exercise's own numbers.
  if (now.items.empty() && now.session_id) {
    for (const journal::RecordId& id : session::get_logged_exercise_ids(state.sets, *now.session_id)) {
      const exercises::Exercise* exercise = state.find_exercise(id);
      if (exercise == nullptr) continue;
      add_item(exercise, {.exercise_id = id, .sets = exercise->sets, .reps = exercise->reps, .rest_s = exercise->rest_s},
               false);
    }
  }
  if (now.routine == nullptr && now.items.empty()) return now;
  if (now.session_id) {
    // The sets are in the order they were logged.
    for (const session::LoggedSet& set : std::views::reverse(state.sets)) {
      if (!is_in_group(set.session_id) || !history::is_set_counted(state, set)) continue;
      now.last = &set;
      break;
    }
    if (now.last != nullptr) now.session_ends_at_ms = shown->ends_at_ms;
  }
  return now;
}

int32_t SessionController::find_selected(const Now& now) const {
  for (size_t index = 0; index < now.items.size(); ++index) {
    if (selected_ == now.items[index].exercise->id) return static_cast<int32_t>(index);
  }
  for (size_t index = 0; index < now.items.size(); ++index) {
    if (now.items[index].done < now.items[index].entry.sets) return static_cast<int32_t>(index);
  }
  return 0;
}

SessionController::Values SessionController::get_values(const Now& now, const Item& item) const {
  const auto kept = values_.find(item.exercise->id);
  if (kept != values_.end()) return kept->second;
  const history::TrainingState& state = ports_.training.get_state();
  const session::SetPrefill prefill =
      session::get_prefill(state.sessions, state.sets, *item.exercise, &item.entry, now.session_id, item.done + 1);
  return {prefill.weight_g, prefill.reps};
}

const session::LoggedSet* SessionController::find_last_of(const Now& now, const journal::RecordId& exercise_id) const {
  if (!now.session_id) return nullptr;
  const session::LoggedSet* last = nullptr;
  for (const session::LoggedSet& set : ports_.training.get_state().sets) {
    if (set.session_id == *now.session_id && set.exercise_id == exercise_id && !set.is_hidden) last = &set;
  }
  return last;
}

// The rest of the last set's exercise: one rule with the rest alarm's (app/model/running_rest.h).
int32_t SessionController::get_rest_s(const Now& now) const {
  return app::get_rest_s(ports_.training.get_state(), now.routine, variant_index_, now.last->exercise_id);
}

// When the running rest ends; only with a last set.
int64_t SessionController::get_rest_end_ms(const Now& now) const {
  // The shown live state's rest (the rest alarm's), while it is this screen's last set's.
  const history::TrainingState& state = ports_.training.get_state();
  const session::LiveState live = get_live(now);
  if (live.session && live.session->last_set_id == now.last->id) {
    return live.session->rest_set_id ? live.session->rest_ends_at_ms : now.last->logged_at_ms;
  }
  // Another session's set (until the screen follows the live state): the same rule, L3, for this one.
  const session::Session* session = state.find_session(now.last->session_id);
  const std::optional<session::RestEnd> legacy = session != nullptr ? session->rest : std::nullopt;
  return session::get_rest_end_ms(legacy, state.find_rest_changes(now.last->id), *now.last, get_rest_s(now));
}

void SessionController::refresh() {
  update_media();
  if (screen_ == nullptr) return;
  const Now now = read();
  const session::LiveState live = get_live(now);
  if (const auto variant = take_shown_variant(live, routine_id_, is_variant_write_pending_)) variant_index_ = *variant;
  // Another device's later set: the selection moves to what comes next (typed values stay with their exercise).
  if (const auto next = follow_.take_selection(live, ports_.training.get_state())) selected_ = *next;
  update();
}

session::LiveState SessionController::get_live(const Now& now) const {
  const history::TrainingState& state = ports_.training.get_state();
  return hooks_.get_live ? hooks_.get_live(state, now.time.unix_ms) : app::decide_live_state(state, now.time.unix_ms);
}

std::optional<RestTarget> SessionController::find_minute_target(const Now& now) const {
  const session::LiveState live = get_live(now);
  if (live.session) return RestTarget{live.session->id, live.session->rest_set_id.value_or(live.session->last_set_id)};
  if (now.last != nullptr) return RestTarget{now.last->session_id, now.last->id};
  return std::nullopt;
}

session::ui::SessionView SessionController::make_view(const Now& now) {
  session::ui::SessionModelInput input;
  input.selected = find_selected(now);
  for (const Item& item : now.items) {
    input.items.push_back({.exercise = item.exercise,
                           .tag = item.is_variant && now.routine != nullptr
                                      ? routines::get_variant_tag(*now.routine, variant_index_)
                                      : "",
                           .done = item.done,
                           .target = item.entry.sets});
  }
  if (!now.items.empty()) {
    const Item& item = now.items[static_cast<size_t>(input.selected)];
    selected_ = item.exercise->id;
    const Values values = get_values(now, item);
    input.weight_g = values.weight_g;
    input.reps = values.reps;
    if (const session::LoggedSet* last = find_last_of(now, item.exercise->id)) {
      input.undo = {.set_number = last->set_number, .weight_g = last->weight_g, .reps = last->reps};
    }
  }
  if (now.last != nullptr) {
    const int64_t end_ms = get_rest_end_ms(now);
    // The wall clock to the ms (a record time has whole seconds): the readout turns with the server's second (SL5).
    input.rest = session::get_rest(end_ms, session::get_rest_total_s(end_ms, *now.last), ports_.wall_clock.get_unix_ms());
  }
  input.error = error_;
  input.journal_state = ports_.training.get_status().state;
  input.is_busy = ports_.training.is_writing() || is_holding_off_;
  const size_t variant_count = now.routine != nullptr ? now.routine->variants.size() : 0;
  for (size_t index = 0; index < variant_count; ++index) {
    input.variant_tags.push_back(routines::get_variant_tag(*now.routine, static_cast<int32_t>(index)));
  }
  input.variant_index = variant_index_;

  session::ui::SessionView view = session::ui::make_session_view(input);
  // Every callback is read by the screen as it is tapped; one that outlives the controller does nothing.
  const std::weak_ptr<bool> alive = alive_;
  const auto bind = [this, alive](auto call) {
    return [this, alive, call] {
      if (!alive.expired()) call(*this);
    };
  };
  view.on_row = [this, alive](int32_t index) {
    if (!alive.expired()) select(index);
  };
  view.on_variant = [this, alive](int32_t index) {
    if (!alive.expired()) set_variant(index);
  };
  view.on_home = [alive, on_home = hooks_.on_home] {
    if (!alive.expired() && on_home) on_home();
  };
  view.on_less_weight = bind([](SessionController& self) { self.step(-1, 0); });
  view.on_more_weight = bind([](SessionController& self) { self.step(1, 0); });
  view.on_less_reps = bind([](SessionController& self) { self.step(0, -1); });
  view.on_more_reps = bind([](SessionController& self) { self.step(0, 1); });
  view.on_log = bind([](SessionController& self) { self.log_set(); });
  view.on_menu = bind([](SessionController& self) { self.update(); });  // the menu reads the set of now
  view.on_undo = bind([](SessionController& self) { self.undo(); });
  view.on_add_minute = bind([](SessionController& self) { self.add_minute(); });
  view.on_how_to = bind([](SessionController& self) { self.open_how_to(); });
  view.on_dumbbell = bind([](SessionController& self) { self.open_dumbbell(); });
  return view;
}

void SessionController::update() {
  if (screen_ == nullptr) return;
  const Now now = read();
  if (now.routine == nullptr && now.items.empty()) {
    // The routine gone and its session ended (or emptied by an undo): nothing left to log here, so HOME comes back.
    // Posted: on_home deletes this controller and its screen.
    ports_.scheduler.post_job([alive = std::weak_ptr<bool>(alive_), on_home = hooks_.on_home] {
      if (!alive.expired() && on_home) on_home();
    });
    return;
  }
  // A +1 MIN tapped during another write: the 100 ms poll (post_tick) comes here until that write has ended.
  const std::optional<RestTarget> shown_rest = find_minute_target(now);
  rest_minute_.poll(shown_rest ? std::optional(shown_rest->set_id) : std::nullopt, now.time, on_minute_written());
  const session::ui::SessionView view = make_view(now);
  session::ui::update_session_screen(screen_, view);
  // The rest's end (its alert wake, the rest alarm on Home Assistant) is app::RestAlarmWatch's, whatever screen shows.
  post_tick(now, view.rest.is_shown);
}

// While a write is in flight, soon: another screen's write (SETTINGS' on leaving it) tells this one nothing, and LOG
// is off until it ends. Else every second while the rest shows; else once, when the running session ends.
void SessionController::post_tick(const Now& now, bool has_rest) {
  const uint32_t tick = ++tick_;
  int64_t wait_ms = 0;
  if (ports_.training.is_writing()) {
    wait_ms = kWritePollMs;
  } else if (has_rest && now.last != nullptr) {
    // SL5: just after the readout's next turn of the second, as the web app redraws.
    wait_ms = session::get_rest_tick_ms(get_rest_end_ms(now), ports_.wall_clock.get_unix_ms());
  } else if (now.session_id) {
    wait_ms = std::max<int64_t>(now.session_ends_at_ms - now.time.unix_ms, kRestTickMs);
  } else {
    return;
  }
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(wait_ms), [this, alive = std::weak_ptr<bool>(alive_), tick] {
    if (!alive.expired() && tick == tick_) update();
  });
}

void SessionController::hold_off(int64_t ms) {
  is_holding_off_ = true;
  ports_.scheduler.post_delayed_job(static_cast<uint32_t>(ms), [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    is_holding_off_ = false;
    update();
  });
}

void SessionController::select(int32_t index) {
  const Now now = read();
  if (index < 0 || static_cast<size_t>(index) >= now.items.size()) return;
  selected_ = now.items[static_cast<size_t>(index)].exercise->id;
  error_.reset();
  update();
}

void SessionController::set_variant(int32_t variant_index) {
  // The write in flight carries the variant it was tapped with: the screen stays on it.
  if (ports_.training.is_writing() || is_holding_off_) return update();
  const Now now = read();
  const int32_t previous = variant_index_;
  variant_index_ = variant_index;
  error_.reset();
  // A journal that takes nothing: the tags only change what is looked at.
  if (now.session_id && ports_.training.get_status().state == journal::JournalState::ok) {
    is_variant_write_pending_ = true;  // the shown variant waits for this write
    ports_.training.set_session_variant(
        *now.session_id, variant_index, now.time,
        [this, alive = std::weak_ptr<bool>(alive_), previous](shared::Result<void> written) {
          if (alive.expired()) return;
          is_variant_write_pending_ = false;
          if (!written) {
            variant_index_ = previous;  // the screen says what the session's record says
            return fail(written.error());
          }
          update();
        });
  }
  update();
}

void SessionController::step(int32_t weight_steps, int32_t rep_steps) {
  const Now now = read();
  if (now.items.empty()) return;
  const Item& item = now.items[static_cast<size_t>(find_selected(now))];
  Values values = get_values(now, item);
  values.weight_g = std::clamp<int32_t>(values.weight_g + weight_steps * kWeightStepG, 0, session::ui::kMaxWeightG);
  values.reps = std::clamp<int32_t>(values.reps + rep_steps, 0, session::ui::kMaxReps);
  values_[item.exercise->id] = values;
  update();
}

void SessionController::log_set() {
  if (ports_.training.is_writing() || is_holding_off_) return update();  // LOG goes off: the tap is not lost unseen
  const Now now = read();
  if (now.items.empty()) return;
  const Item& item = now.items[static_cast<size_t>(find_selected(now))];
  const Values values = get_values(now, item);
  const journal::RecordId exercise_id = item.exercise->id;
  values_[exercise_id] = values;  // the form keeps them if the write fails
  // L1's joining on the shown state: its session when the routine matches, else the routine's own running session.
  const std::optional<journal::RecordId> join =
      find_join_session(get_live(now), ports_.training.get_state(), routine_id_, now.time.unix_ms);
  // Nothing to join (a pulled or live session counts): this set starts a session of the device's own.
  const bool is_first_of_session = !join;
  error_.reset();
  ports_.training.log_set(
      {.routine_id = routine_id_,
       .variant_index = variant_index_,
       .exercise_id = exercise_id,
       .weight_g = values.weight_g,
       .reps = values.reps,
       .is_join_decided = true,
       .join_session_id = join},
      now.time,
      [this, alive = std::weak_ptr<bool>(alive_), exercise_id, on_hold_off = hooks_.on_hold_off,
       clock = &ports_.wall_clock, is_first_of_session, triggers = &ports_.triggers, training = &ports_.training,
       ha_settings = &ha_settings_](shared::Result<session::LoggedSet> written) {
        // Before the check: the music starts even when ‹ HOME was tapped during the write. While this screen is
        // there, its media bar shows the run as a WORKOUT MUSIC tap (R44).
        if (written && is_first_of_session) {
          const history::TrainingState& state = training->get_state();
          triggers->run_auto_workout_music(
              written->session_id, ha_settings->get_settings(), state,
              [this, alive](const trigger::TriggerButton& button) {
                if (!alive.expired()) taps_.show_sending(button);
              },
              [this, alive](const trigger::TriggerButton& button, shared::Result<void> result) {
                if (!alive.expired()) taps_.show_answer(button.id, result);
              });
        }
        // Before the check: ‹ HOME and back inside the hold-off must still hold off.
        if (written && on_hold_off) on_hold_off(clock->get_uptime_ms() + kLogHoldOffMs);
        if (alive.expired()) return;
        if (!written) return fail(written.error());
        values_.erase(exercise_id);  // the next set starts at its own prefill
        hold_off(kLogHoldOffMs);
        update();
      });
  update();  // LOG is inert while the write is in flight
}

void SessionController::undo() {
  const Now now = read();
  if (now.items.empty()) return;
  const journal::RecordId exercise_id = now.items[static_cast<size_t>(find_selected(now))].exercise->id;
  const session::LoggedSet* last = find_last_of(now, exercise_id);
  if (last == nullptr) return;
  error_.reset();
  ports_.training.hide_set(last->id, now.time,
                           [this, alive = std::weak_ptr<bool>(alive_), exercise_id](shared::Result<void> written) {
                             if (alive.expired()) return;
                             if (!written) return fail(written.error());
                             values_.erase(exercise_id);
                             update();
                           });
  update();
}

// One new rest change for the rest on screen, so every device counts to the same end (RestMinute keeps a tap made
// during another write).
void SessionController::add_minute() {
  const Now now = read();
  // Taps act on the state on screen (spec "Devices"): a tap right after a live message, before its pull, names the
  // server's set.
  const std::optional<RestTarget> target = find_minute_target(now);
  if (!target) return;
  error_.reset();
  rest_minute_.tap(target->session_id, target->set_id, now.time, on_minute_written());
  update();  // LOG is inert while a write is in flight, and the tick looks again
}

// A refused write says so, as a set's.
history::TrainingStore::Done SessionController::on_minute_written() {
  return [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> written) {
    if (alive.expired()) return;
    if (!written) return fail(written.error());
    update();
  };
}

void SessionController::open_how_to() {
  const Now now = read();
  if (screen_ == nullptr || now.items.empty()) return;
  const exercises::Exercise& exercise = *now.items[static_cast<size_t>(find_selected(now))].exercise;
  exercises::ui::open_how_to_layer(screen_, exercise, make_how_to_view(exercise));
  // Timed outside the tap's event: what a picture costs to draw on the board.
  ports_.scheduler.post_delayed_job(0, [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired() || screen_ == nullptr) return;
    log("app: how to drawn in " + std::to_string(ui_kit::measure_redraw_ms(screen_)) + " ms");
  });
}

void SessionController::open_dumbbell() {
  const Now now = read();
  if (screen_ == nullptr || now.items.empty()) return;
  const Item& item = now.items[static_cast<size_t>(find_selected(now))];
  const journal::RecordId exercise_id = item.exercise->id;
  dumbbell_exercise_ = exercise_id;
  const std::weak_ptr<bool> alive = alive_;
  dumbbell_layer_ = session::ui::open_dumbbell_layer(
      screen_, make_dumbbell_view(now, item),
      {.on_use = [this, alive, exercise_id](int32_t weight_g) {
         if (!alive.expired()) use_weight(exercise_id, weight_g);
       },
       .on_less = [this, alive] {
         if (!alive.expired()) step_dumbbell(-1);
       },
       .on_more = [this, alive] {
         if (!alive.expired()) step_dumbbell(1);
       }});
}

// The dumbbell layer for an exercise's form: its handle and the owned plates; - and + while there is a next load.
session::ui::DumbbellView SessionController::make_dumbbell_view(const Now& now, const Item& item) const {
  const history::TrainingState& state = ports_.training.get_state();
  const session::Handle* handle = find_handle(*item.exercise);
  const int32_t dumbbells = item.exercise->dumbbell_count;
  const int32_t weight_g = get_values(now, item).weight_g;
  std::optional<session::DumbbellPlan> plan;
  if (handle != nullptr) plan = session::plan_dumbbell(weight_g, *handle, state.plates, dumbbells);
  if (!plan) return session::ui::make_no_handle_view();
  session::ui::DumbbellView view = session::ui::make_dumbbell_view(*plan, *handle, dumbbells);
  view.can_less = session::find_next_load(weight_g, -1, *handle, state.plates, dumbbells, session::ui::kMaxWeightG)
                      .has_value();
  view.can_more = session::find_next_load(weight_g, 1, *handle, state.plates, dumbbells, session::ui::kMaxWeightG)
                      .has_value();
  return view;
}

// The dumbbell layer's - or +: the next load becomes the form's weight, and the layer shows it (the plates move).
void SessionController::step_dumbbell(int32_t direction) {
  if (!session::ui::is_dumbbell_layer_open(dumbbell_layer_) || !dumbbell_exercise_) return;
  const Now now = read();
  const auto item = std::ranges::find_if(now.items, [this](const Item& each) {
    return each.exercise->id == *dumbbell_exercise_;
  });
  const session::Handle* handle = item == now.items.end() ? nullptr : find_handle(*item->exercise);
  if (handle == nullptr) return;
  Values values = get_values(now, *item);
  const std::optional<int32_t> next =
      session::find_next_load(values.weight_g, direction, *handle, ports_.training.get_state().plates,
                              item->exercise->dumbbell_count, session::ui::kMaxWeightG);
  if (!next) return;
  values.weight_g = *next;
  values_[item->exercise->id] = values;
  update();
  session::ui::update_dumbbell_layer(dumbbell_layer_, make_dumbbell_view(now, *item));
}

// The exercise's handle, else the default one, else any.
const session::Handle* SessionController::find_handle(const exercises::Exercise& exercise) const {
  const session::Handle* found = nullptr;
  for (const session::Handle& handle : ports_.training.get_state().handles) {
    if (handle.is_hidden) continue;
    if (exercise.handle_id == handle.id) return &handle;
    if (found == nullptr || (handle.is_default && !found->is_default)) found = &handle;
  }
  return found;
}

void SessionController::use_weight(const journal::RecordId& exercise_id, int32_t weight_g) {
  const Now now = read();
  for (const Item& item : now.items) {
    if (item.exercise->id != exercise_id) continue;
    Values values = get_values(now, item);
    values.weight_g = weight_g;
    values_[exercise_id] = values;
    update();
    return;
  }
}

void SessionController::fail(shared::Error error) {
  // A tap while another write is in flight: nothing was refused for good, so nothing is said.
  if (error == shared::Error::busy) return update();
  error_ = error == shared::Error::storage_full ? copy::CopyId::log_full : copy::CopyId::log_failed;
  update();
}

}  // namespace app::ui
