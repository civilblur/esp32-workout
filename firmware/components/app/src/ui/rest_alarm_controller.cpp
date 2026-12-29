// RestAlarmController: see rest_alarm_controller.h.
#include "rest_alarm_controller.h"

#include <utility>
#include <vector>

#include "entity_picker_opening.h"
#include "history/model/training_settings.h"
#include "home_assistant/ui/ha_settings_views.h"
#include "settings/ui/settings_view.h"

namespace app::ui {

using home_assistant::HaRestAlarm;
using home_assistant::HaSettings;
using home_assistant::RestAlarmTest;

RestAlarmController::RestAlarmController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks)
    : ports_(ports), ha_settings_(ha_settings), hooks_(std::move(hooks)), picker_source_(ports_.home_assistant) {}

RestAlarmController::~RestAlarmController() { *alive_ = false; }

void RestAlarmController::log(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

std::function<void()> RestAlarmController::post(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), then = std::move(then)] {
    if (alive.expired()) return;
    ports_.scheduler.post_job([alive, then] {
      if (!alive.expired()) then();
    });
  };
}

void RestAlarmController::open() {
  test_ = RestAlarmTest::idle;
  page_ = home_assistant::open_rest_alarm_page(make_view());
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(page_.screen, 0));
}

void RestAlarmController::refresh() {
  if (ports_.home_assistant.get_status() != home_assistant::HaStatus::connected &&
      test_ != RestAlarmTest::sending) {
    test_ = RestAlarmTest::idle;  // SEND TEST's words were about a connection that is gone
  }
  fill();
}

void RestAlarmController::fill() {
  if (page_.screen != nullptr) home_assistant::fill_rest_alarm_page(page_, make_view());
}

// The example the page shows and SEND TEST sends: the last set's exercise and the set after it (the alarm says what
// comes next); with no set yet, the first exercise's set 1.
std::string RestAlarmController::make_message() const {
  const history::TrainingState& state = ports_.training.get_state();
  for (auto set = state.sets.rbegin(); set != state.sets.rend(); ++set) {
    if (set->is_hidden) continue;
    if (const exercises::Exercise* exercise = state.find_exercise(set->exercise_id)) {
      return home_assistant::make_rest_alarm_message(exercise->name, set->set_number + 1);
    }
  }
  for (const exercises::Exercise& exercise : state.exercises) {
    if (!exercise.is_hidden) return home_assistant::make_rest_alarm_message(exercise.name, 1);
  }
  return home_assistant::make_rest_alarm_message("", 1);
}

home_assistant::RestAlarmView RestAlarmController::make_view() {
  const history::TrainingSettings& training = ports_.training.get_state().settings;
  home_assistant::RestAlarmView view = home_assistant::make_rest_alarm_view(
      {.settings = ha_settings_.get_settings(),
       .status = ports_.home_assistant.get_status(),
       .has_server = ports_.sync.get_server_address().has_value(),
       .rest_alarm = history::get_rest_alarm(training),
       .stop_s = training.rest_alarm_stop_s,
       .message = make_message(),
       .test = test_,
       .test_error = test_error_,
       .not_saved = has_failed_ ? settings::ui::get_not_saved_text(ports_.training.get_status().state)
                                : std::string()});
  view.on_back = post([this] {
    if (hooks_.on_close) hooks_.on_close();
  });
  view.on_log_in = post([this] {
    if (hooks_.open_home_assistant) hooks_.open_home_assistant();
  });
  view.on_choice = [this, alive = std::weak_ptr<bool>(alive_)](int32_t choice) {
    if (alive.expired()) return;
    post([this, choice] { choose(choice); })();
  };
  view.on_pick = post([this] { open_pick(); });
  view.on_speaker = post([this] { open_speaker_pick(); });
  view.on_test = post([this] { send_test(); });
  return view;
}

// In use at once, saved in the record; a refusal puts the record's back (HaSettingsController) and says so here.
void RestAlarmController::change(const std::function<void(HaSettings&)>& change, std::string_view line) {
  log(line);
  has_failed_ = false;
  ++test_count_;  // SEND TEST's answer was about the choice before
  test_ = RestAlarmTest::idle;
  ha_settings_.change_settings(change, [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
    if (alive.expired()) return;
    if (!result) log("rest alarm: choice not saved");
    post([this, is_saved = result.has_value()] {
      has_failed_ = !is_saved;
      fill();
    })();
  });
  fill();
}

void RestAlarmController::choose(int32_t choice) {
  const HaRestAlarm alarm = home_assistant::to_rest_alarm(choice);
  if (alarm == ha_settings_.get_settings().ha_rest_alarm) return;
  change(
      [alarm](HaSettings& settings) {
        settings.ha_rest_alarm = alarm;
        settings.unknown_ha_rest_alarm.reset();  // this device's choice now
      },
         alarm == HaRestAlarm::speaker  ? "rest alarm: speaker"
         : alarm == HaRestAlarm::notify ? "rest alarm: notify"
                                        : "rest alarm: off");
}

void RestAlarmController::open_picker(const home_assistant::PickerSpec& spec, std::optional<std::string> selected_id,
                                      std::function<void(std::optional<home_assistant::EntityOption>)> on_pick) {
  open_owned_picker(lv_screen_active(),
                    {.source = picker_source_,
                     .scheduler = ports_.scheduler,
                     .alive = alive_,
                     .open_ha_page = post([this] {
                       if (hooks_.open_home_assistant) hooks_.open_home_assistant();
                     })},
                    spec, std::move(selected_id), std::move(on_pick));
}

// The Settings rows' own pickers, picked on purpose here: the same record fields MUSIC and the reminders use. With no
// server, PAIR WITH SERVER: the Server page.
void RestAlarmController::open_pick() {
  const HaSettings settings = ha_settings_.get_settings();
  if (settings.ha_rest_alarm == HaRestAlarm::speaker && home_assistant::get_alarm_speaker(settings) &&
      !ports_.sync.get_server_address().has_value()) {
    if (hooks_.open_server) hooks_.open_server();
    return;
  }
  if (settings.ha_rest_alarm == HaRestAlarm::notify && !settings.notify_action) {
    open_picker(home_assistant::make_notify_picker_spec(), std::nullopt,
                [this](std::optional<home_assistant::EntityOption> option) {
                  std::optional<std::string> action;
                  if (option) action = std::string(option->entity_id);
                  change([&action](HaSettings& settings) { settings.notify_action = action; },
                         action ? "settings: notify action set" : "settings: no notify action");
                });
  }
}

// The Alarm speaker row's picker: Same as media player (the pinned row) empties the choice.
void RestAlarmController::open_speaker_pick() {
  const HaSettings settings = ha_settings_.get_settings();
  std::optional<std::string> selected;
  if (settings.rest_alarm_speaker) selected = std::string(settings.rest_alarm_speaker->entity_id);
  open_picker(home_assistant::make_alarm_speaker_picker_spec(settings.media_player), std::move(selected),
              [this](std::optional<home_assistant::EntityOption> option) {
                const bool is_set = option.has_value();
                change([&option](HaSettings& settings) { settings.rest_alarm_speaker = std::move(option); },
                       is_set ? "rest alarm: speaker set" : "rest alarm: speaker default");
              });
}

void RestAlarmController::send_test() {
  if (ports_.rest_alarm == nullptr || test_ == RestAlarmTest::sending) return;
  test_ = RestAlarmTest::sending;
  const uint32_t count = ++test_count_;
  log("rest alarm: test");
  const history::TrainingSettings& training = ports_.training.get_state().settings;
  ports_.rest_alarm->send_test(
      ha_settings_.get_settings(),
      {.message = make_message(), .rest_alarm = history::get_rest_alarm(training), .stop_s = training.rest_alarm_stop_s},
      [this, alive = std::weak_ptr<bool>(alive_), count](shared::Result<void> result) {
        if (alive.expired()) return;
        post([this, count, result] {
          if (count != test_count_) return;
          test_ = result ? RestAlarmTest::sent : RestAlarmTest::failed;
          if (!result) test_error_ = result.error();
          fill();
        })();
      });
  fill();
}

}  // namespace app::ui
