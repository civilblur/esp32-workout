#pragma once
// What Settings → HOME ASSISTANT's Rest alarm on Home Assistant row and page show (Settings.dc.html,
// RestAlarm.dc.html; GLOSSARY "Rest alarm on Home Assistant", "Voice"), as plain data with every word from the copy
// table (no LVGL; src/ui/rest_alarm_view_copy.cpp), and the message itself.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/port/ha_connection.h"
#include "home_assistant/service/entity_picker_source.h"
#include "home_assistant/ui/ha_view.h"
#include "shared/model/error.h"

namespace home_assistant {

// `Rest over. Shoulder press, set 2.`: the exercise and the number of the set to do next.
std::string make_rest_alarm_message(std::string_view exercise_name, int32_t set_number);

// The row's value: Off, Notify or Speaker; with a target missing what is missing, in warn (No Music player before No
// voice).
HaRowValue make_rest_alarm_row_value(const HaSettings& settings);

// VOICE's picker: the tts entities, None pinned first, no states.
PickerSpec make_voice_picker_spec();

// SEND TEST's state.
enum class RestAlarmTest { idle, sending, sent, failed };

// The missing target a PICK … button opens the picker of.
enum class RestAlarmPick { none, notify_action, media_player };

struct RestAlarmInput {
  HaSettings settings;
  HaStatus status = HaStatus::logged_out;
  std::string message;  // the example the page shows and SEND TEST sends
  RestAlarmTest test = RestAlarmTest::idle;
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
  std::string line;  // where it goes, or what is missing
  bool is_line_warn = false;
  RestAlarmPick pick = RestAlarmPick::none;
  std::string pick_action;  // the PICK … button's words; empty with none
  bool has_voice = false;   // Speaker: the VOICE row
  std::string voice_label;
  std::string voice_value;  // the voice's name, or None
  bool is_voice_dim = false;    // logged out
  std::string voice_warn;       // no voice; empty: none
  bool has_message = false;     // something can be sent
  std::string message_label;
  std::string message;
  bool has_test = false;  // with the message, connected
  std::string test_action;  // SEND TEST, or Sending… while it sends
  bool is_test_busy = false;
  std::string test_result;  // Sent. or why not; empty: none
  bool is_test_result_warn = false;

  std::function<void()> on_back, on_log_in, on_pick, on_voice, on_test;
  std::function<void(int32_t)> on_choice;  // the index of choices
};

// The view without its callbacks.
RestAlarmView make_rest_alarm_view(const RestAlarmInput& input);

// HaRestAlarm for a choice's index, and back.
HaRestAlarm to_rest_alarm(int32_t choice);
int32_t to_rest_alarm_choice(HaRestAlarm alarm);

}  // namespace home_assistant
