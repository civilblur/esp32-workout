#pragma once
// What Settings → HOME ASSISTANT's Rest alarm on Home Assistant row and page show (Settings.dc.html,
// RestAlarm.dc.html; GLOSSARY "Rest alarm on Home Assistant", "Rest alarm"), as plain data with every word from the copy
// table (no LVGL; src/ui/rest_alarm_view_copy.cpp). The message itself: home_assistant/model/rest_alarm.h.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/model/rest_alarm.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/service/entity_picker_source.h"
#include "home_assistant/ui/ha_view.h"
#include "shared/model/error.h"

namespace home_assistant {

// The row's value: Off, Notify or Speaker; with a target missing what is missing, in warn (No speaker, then No
// sound, then Not paired). has_server: the board knows a server address; rest_alarm: the `settings` record's.
HaRowValue make_rest_alarm_row_value(const HaSettings& settings, bool has_server, std::string_view rest_alarm);

// A sound's name on screen: Chime, Pulse, Bell, Triple beep.
std::string get_sound_text(RestAlarmSound sound);

// SEND TEST's state (GLOSSARY "Stop test"): playing while the Speaker's test sound rings (the button is STOP TEST),
// stopped after a tap stopped it, sent after it ended by itself (or for Notify).
enum class RestAlarmTest { idle, sending, playing, stopped, sent, failed };

struct RestAlarmInput {
  HaSettings settings;
  HaStatus status = HaStatus::logged_out;
  bool has_server = false;  // the board knows a server address (the Speaker's sound comes from it)
  std::string rest_alarm;   // the `settings` record's rest_alarm as stored: the Speaker's sound
  int32_t stop_s = 10;      // Alarm stops after: how long the Speaker's sound rings
  std::string message;  // the example the page shows and SEND TEST sends
  RestAlarmTest test = RestAlarmTest::idle;
  // playing, stopped, sent: the speakers the test played on (make_speaker_names) and how many; empty: the choice's now.
  std::string test_names;
  size_t test_count = 0;
  shared::Error test_error = shared::Error::remote_rejected;  // with failed
  std::string not_saved;  // a refused change's line; empty: none
};

struct RestAlarmView {
  std::string title;
  std::string back;
  std::string not_saved;  // warn, on top
  std::string log_in_line;  // logged out: the line and LOG IN on top; empty: not logged out
  std::string log_in_action;
  std::string cant_reach;   // warn on top while Home Assistant can't be reached; empty: none
  std::vector<std::string> choices;  // OFF, NOTIFY, SPEAKER
  int32_t selected = 0;
  // Notify only (owner 2026-12-29: notify, speakers and light were "quite mixed up"; only this alarm uses it): the
  // Notify action row, its value the action's name or None (the line under it says so in warn); a tap opens the
  // notify picker (on_notify).
  bool has_notify_row = false;
  std::string notify_label;
  std::string notify_value;
  // Speaker only: the Alarm speakers row (the one's name, `2 speakers`, Same as media player, or None with neither:
  // the line under it says so in warn); a tap opens its picker (on_speaker).
  bool has_speaker_row = false;
  std::string speaker_label;
  std::string speaker_value;
  std::string line;  // where it goes, or what is missing
  bool is_line_warn = false;
  std::string pick_action;  // the PAIR WITH SERVER button's words; empty with none
  bool has_message = false;     // something can be sent: MESSAGE (Notify) or SOUND (Speaker)
  std::string message_label;    // MESSAGE or SOUND
  std::string message;          // the message, or the sound, how long it rings and where it is picked
  bool has_test = false;  // with the message, connected
  std::string test_action;  // SEND TEST, Sending… while it sends, STOP TEST while the test sound rings
  bool is_test_busy = false;
  bool is_test_stop = false;  // STOP TEST: the accent look, a tap stops the sound (on_test still)
  std::string test_result;  // Sent. or why not; empty: none
  bool is_test_result_warn = false;

  std::function<void()> on_back, on_log_in, on_pick, on_test, on_speaker, on_notify;
  std::function<void(int32_t)> on_choice;  // the index of choices
};

// The view without its callbacks.
RestAlarmView make_rest_alarm_view(const RestAlarmInput& input);

// The Alarm speakers row's value: the one's name, `2 speakers` (and up), Same as media player (none chosen, a Media
// player chosen), or None.
std::string make_alarm_speaker_row_text(const HaSettings& settings);
// The speakers' names as one phrase, sorted as the picker sorts them: `A`, `A and B`, `A, B and C`.
std::string make_speaker_names(std::vector<EntityOption> speakers);
// The Alarm speakers' picker (DESIGN-LANGUAGE "Several of a list"): media players with their states and a checkbox
// each, search, no segments, at most kMaxAlarmSpeakers; Same as media player (over the player's name; None over None
// set with no Media player) pinned first.
PickerSpec make_alarm_speaker_picker_spec(const std::optional<EntityOption>& player);

// HaRestAlarm for a choice's index, and back.
HaRestAlarm to_rest_alarm(int32_t choice);
int32_t to_rest_alarm_choice(HaRestAlarm alarm);

}  // namespace home_assistant
