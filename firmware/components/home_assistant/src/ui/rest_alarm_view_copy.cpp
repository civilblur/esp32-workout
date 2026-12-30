// The Rest alarm on Home Assistant row's and page's words: see home_assistant/ui/rest_alarm_views.h.
#include <array>
#include <string>
#include <vector>

#include "copy/copy.h"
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

HaRowValue make_rest_alarm_row_value(const HaSettings& settings, bool has_server, std::string_view rest_alarm) {
  switch (get_rest_alarm_missing(settings, has_server, rest_alarm)) {
    case RestAlarmMissing::notify_action: return {.text = get_words(CopyId::rest_alarm_no_action), .is_warn = true};
    case RestAlarmMissing::speaker: return {.text = get_words(CopyId::rest_alarm_no_speaker), .is_warn = true};
    case RestAlarmMissing::sound: return {.text = get_words(CopyId::rest_alarm_no_sound), .is_warn = true};
    case RestAlarmMissing::server: return {.text = get_words(CopyId::rest_alarm_no_server), .is_warn = true};
    case RestAlarmMissing::none: break;
  }
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::notify: return {.text = get_words(CopyId::ha_notify)};
    case HaRestAlarm::speaker: return {.text = get_words(CopyId::rest_alarm_speaker)};
    case HaRestAlarm::off: break;
  }
  return {.text = get_words(CopyId::off)};
}

std::string get_sound_text(RestAlarmSound sound) {
  switch (sound) {
    case RestAlarmSound::chime: return get_words(CopyId::rest_alarm_chime);
    case RestAlarmSound::pulse: return get_words(CopyId::rest_alarm_pulse);
    case RestAlarmSound::bell: return get_words(CopyId::rest_alarm_bell);
    case RestAlarmSound::triple_beep: return get_words(CopyId::rest_alarm_triple_beep);
  }
  return get_words(CopyId::rest_alarm_chime);
}

std::string make_alarm_speaker_row_text(const HaSettings& settings) {
  const std::vector<EntityOption>& speakers = settings.rest_alarm_speakers;
  if (speakers.size() == 1) return std::string(speakers.front().name);
  if (speakers.size() > 1) return format_words(CopyId::alarm_speakers_count, std::to_string(speakers.size()));
  return get_words(settings.media_player ? CopyId::ha_same_as_player : CopyId::picker_none);
}

std::string make_speaker_names(std::vector<EntityOption> speakers) {
  sort_options_by_name(speakers);
  if (speakers.empty()) return {};
  if (speakers.size() == 1) return std::string(speakers.front().name);
  std::string before;
  for (size_t index = 0; index + 1 < speakers.size(); ++index) {
    if (index > 0) before += get_words(CopyId::alarm_speakers_comma);
    before += speakers[index].name;
  }
  const std::string last(speakers.back().name);
  const std::array<std::string_view, 2> values{before, last};
  return copy::format_copy(CopyId::alarm_speakers_two, copy::Language::en, values);
}

PickerSpec make_alarm_speaker_picker_spec(const std::optional<EntityOption>& player) {
  PickerSpec spec = make_music_player_picker_spec();
  spec.title = get_words(CopyId::ha_alarm_speaker);
  spec.has_player_state_filter = false;  // ACTIVE would hide a ticked speaker that is idle (UX review 2026-12-29)
  spec.is_multi = true;
  spec.max_ticked = kMaxAlarmSpeakers;
  spec.full_line = get_words(CopyId::alarm_speakers_full);
  set_same_as_player_row(spec, player);
  return spec;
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
  const RestAlarmMissing missing = get_rest_alarm_missing(settings, input.has_server, input.rest_alarm);
  switch (settings.ha_rest_alarm) {
    case HaRestAlarm::off: view.line = get_words(CopyId::rest_alarm_off_line); break;
    case HaRestAlarm::notify:
      view.has_notify_row = true;
      view.notify_label = get_words(CopyId::ha_notify_action);
      view.notify_value = make_notify_row_text(settings.notify_action);
      if (missing == RestAlarmMissing::notify_action) {
        view.line = get_words(CopyId::rest_alarm_pick_action);  // the row above is the picker: no button
        view.is_line_warn = true;
      } else {
        view.line = format_words(CopyId::rest_alarm_notify_line, make_notify_name(*settings.notify_action));
      }
      break;
    case HaRestAlarm::speaker:
      view.has_speaker_row = true;
      view.speaker_label = get_words(CopyId::ha_alarm_speaker);
      view.speaker_value = make_alarm_speaker_row_text(settings);
      if (missing == RestAlarmMissing::speaker) {
        view.line = get_words(CopyId::rest_alarm_pick_speaker);  // the row above is the picker: no button
        view.is_line_warn = true;
      } else if (missing == RestAlarmMissing::sound) {
        view.line = get_words(CopyId::rest_alarm_pick_sound);  // picked on the web: no button
        view.is_line_warn = true;
      } else if (missing == RestAlarmMissing::server) {
        view.line = get_words(CopyId::rest_alarm_pick_server);
        view.is_line_warn = true;
        view.pick_action = get_words(CopyId::rest_alarm_pick_server_button);
      } else {
        view.line = format_words(CopyId::rest_alarm_speaker_line, make_speaker_names(get_alarm_speakers(settings)));
      }
      break;
  }
  view.has_message = settings.ha_rest_alarm != HaRestAlarm::off && missing == RestAlarmMissing::none;
  if (view.has_message && settings.ha_rest_alarm == HaRestAlarm::speaker) {
    view.message_label = get_words(CopyId::rest_alarm_sound_label);
    const std::string sound = get_sound_text(get_speaker_sound(input.rest_alarm));
    const std::string seconds = std::to_string(get_ring_seconds(input.stop_s));
    const std::array<std::string_view, 2> values{sound, seconds};
    view.message = copy::format_copy(CopyId::rest_alarm_sound, copy::Language::en, values);
  } else if (view.has_message) {
    view.message_label = get_words(CopyId::rest_alarm_message_label);
    view.message = input.message;
  }
  view.has_test = view.has_message && input.status == HaStatus::connected;
  if (view.has_test) {
    const bool is_speaker = settings.ha_rest_alarm == HaRestAlarm::speaker;
    const std::vector<EntityOption> speakers = get_alarm_speakers(settings);
    const std::string names = !input.test_names.empty() ? input.test_names
                              : is_speaker            ? make_speaker_names(speakers)
                                                      : std::string();
    const bool is_several = (input.test_names.empty() ? speakers.size() : input.test_count) > 1;
    view.is_test_busy = input.test == RestAlarmTest::sending;
    view.is_test_stop = is_speaker && input.test == RestAlarmTest::playing;
    view.test_action = get_words(view.is_test_busy   ? CopyId::trigger_sending
                                 : view.is_test_stop ? CopyId::rest_alarm_stop_test
                                                     : CopyId::rest_alarm_send_test);
    // Speaker: Home Assistant took it, but only the player fetches the sound from the server.
    if (view.is_test_stop) {
      view.test_result =
          format_words(is_several ? CopyId::rest_alarm_playing_speakers : CopyId::rest_alarm_playing, names);
    }
    if (input.test == RestAlarmTest::stopped) view.test_result = get_words(CopyId::rest_alarm_stopped);
    if (input.test == RestAlarmTest::sent) {
      view.test_result =
          is_speaker
              ? format_words(is_several ? CopyId::rest_alarm_sent_speakers : CopyId::rest_alarm_sent_speaker, names)
              : get_words(CopyId::rest_alarm_sent);
    }
    if (input.test == RestAlarmTest::failed) {
      view.test_result = get_test_failure(input.test_error);
      view.is_test_result_warn = true;
    }
  }
  return view;
}

}  // namespace home_assistant
