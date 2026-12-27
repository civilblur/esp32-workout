// The Rest alarm on Home Assistant row's and page's words: see home_assistant/ui/rest_alarm_views.h.
#include <array>
#include <string>

#include "copy/copy.h"
#include "home_assistant/model/entity_domains.h"
#include "home_assistant/model/rest_alarm.h"
#include "home_assistant/ui/ha_settings_views.h"
#include "home_assistant/ui/rest_alarm_views.h"

namespace home_assistant {
namespace {

using copy::CopyId;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_words(CopyId id, std::string_view value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

// Why SEND TEST failed, as a trigger tap says it. Connected but not sendable (a stored notify action that is not a
// plain name, memory ran out): Home Assistant couldn't run it, not Can't reach.
std::string get_test_failure(shared::Error error) {
  if (error == shared::Error::auth_rejected) return get_words(CopyId::picker_log_in_first);
  if (error == shared::Error::timed_out) return get_words(CopyId::trigger_no_answer);
  if (error == shared::Error::remote_rejected || error == shared::Error::unsupported ||
      error == shared::Error::forbidden || error == shared::Error::not_found ||
      error == shared::Error::input_invalid || error == shared::Error::storage_failed) {
    return get_words(CopyId::trigger_refused);
  }
  return get_words(CopyId::ha_cant_reach);
}

}  // namespace

std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number) {
  const std::string number = std::to_string(set_number);
  const std::array<std::string_view, 2> values{exercise_name, number};
  return copy::format_copy(CopyId::rest_alarm_message, copy::Language::en, values);
}

HaRowValue make_rest_alarm_row_value(const HaSettings& settings) {
  switch (get_rest_alarm_missing(settings)) {
    case RestAlarmMissing::notify_action: return {.text = get_words(CopyId::rest_alarm_no_action), .is_warn = true};
    case RestAlarmMissing::media_player: return {.text = get_words(CopyId::rest_alarm_no_player), .is_warn = true};
    case RestAlarmMissing::voice: return {.text = get_words(CopyId::rest_alarm_no_voice), .is_warn = true};
    case RestAlarmMissing::none: break;
  }
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::notify: return {.text = get_words(CopyId::ha_notify)};
    case HaRestAlarm::speaker: return {.text = get_words(CopyId::rest_alarm_speaker)};
    case HaRestAlarm::off: break;
  }
  return {.text = get_words(CopyId::off)};
}

PickerSpec make_voice_picker_spec() {
  return {.title = get_words(CopyId::rest_alarm_voice),
          .domains = kTtsDomains,
          .has_player_state_filter = false,
          .pinned_label = get_words(CopyId::picker_none),
          .keep = {},
          .shows_states = false,
          .to_state_text = {}};
}

HaRestAlarm to_rest_alarm(int32_t choice) {
  return choice == 1 ? HaRestAlarm::notify : choice == 2 ? HaRestAlarm::speaker : HaRestAlarm::off;
}

int32_t to_rest_alarm_choice(HaRestAlarm alarm) {
  return alarm == HaRestAlarm::notify ? 1 : alarm == HaRestAlarm::speaker ? 2 : 0;
}

RestAlarmView make_rest_alarm_view(const RestAlarmInput& input) {
  const HaSettings& settings = input.settings;
  RestAlarmView view;
  view.title = get_words(CopyId::rest_alarm_ha);
  view.back = get_words(CopyId::back);
  view.not_saved = input.not_saved;
  const bool is_logged_out = input.status == HaStatus::logged_out;
  if (is_logged_out) {
    view.log_in_line = get_words(CopyId::picker_log_in_first);
    view.log_in_action = get_words(CopyId::ha_log_in);
  }
  if (input.status == HaStatus::unreachable) view.cant_reach = get_words(CopyId::rest_alarm_cant_reach);
  view.choices = {get_words(CopyId::off), get_words(CopyId::ha_notify), get_words(CopyId::rest_alarm_speaker)};
  view.selected = to_rest_alarm_choice(settings.ha_rest_alarm);
  const RestAlarmMissing missing = get_rest_alarm_missing(settings);
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::off: view.line = get_words(CopyId::rest_alarm_off_line); break;
    case HaRestAlarm::notify:
      if (missing == RestAlarmMissing::notify_action) {
        view.line = get_words(CopyId::rest_alarm_pick_action);
        view.is_line_warn = true;
        view.pick_action = get_words(CopyId::rest_alarm_pick_action_button);
      } else {
        view.line = format_words(CopyId::rest_alarm_notify_line, make_notify_name(*settings.notify_action));
      }
      break;
    case HaRestAlarm::speaker:
      if (missing == RestAlarmMissing::media_player) {
        view.line = get_words(CopyId::rest_alarm_pick_player);
        view.is_line_warn = true;
        view.pick_action = get_words(CopyId::rest_alarm_pick_player_button);
      } else {
        view.line = format_words(CopyId::rest_alarm_speaker_line, settings.media_player->name);
      }
      view.has_voice = true;
      view.voice_label = get_words(CopyId::rest_alarm_voice);
      view.voice_value = settings.ha_rest_alarm_voice ? std::string(settings.ha_rest_alarm_voice->name)
                                                      : get_words(CopyId::picker_none);
      if (!settings.ha_rest_alarm_voice) view.voice_warn = get_words(CopyId::rest_alarm_pick_voice);
      break;
  }
  view.has_message = settings.ha_rest_alarm != HaRestAlarm::off && missing == RestAlarmMissing::none;
  if (view.has_message) {
    view.message_label = get_words(CopyId::rest_alarm_message_label);
    view.message = input.message;
  }
  view.has_test = view.has_message && input.status == HaStatus::connected;
  if (view.has_test) {
    view.is_test_busy = input.test == RestAlarmTest::sending;
    view.test_action = get_words(view.is_test_busy ? CopyId::trigger_sending : CopyId::rest_alarm_send_test);
    if (input.test == RestAlarmTest::sent) view.test_result = get_words(CopyId::rest_alarm_sent);
    if (input.test == RestAlarmTest::failed) {
      view.test_result = get_test_failure(input.test_error);
      view.is_test_result_warn = true;
    }
  }
  return view;
}

}  // namespace home_assistant
