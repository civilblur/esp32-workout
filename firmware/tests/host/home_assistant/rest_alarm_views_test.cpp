// The Rest alarm on Home Assistant row and page (home_assistant/ui/rest_alarm_views.h; RestAlarm.dc.html,
// Settings.dc.html).
#include "home_assistant/ui/rest_alarm_views.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using home_assistant::HaRestAlarm;
using home_assistant::HaSettings;
using home_assistant::HaStatus;
using home_assistant::RestAlarmInput;
using home_assistant::RestAlarmTest;
using home_assistant::RestAlarmView;

namespace {

constexpr const char* kMessage = "Rest over. Shoulder press, set 2.";

HaSettings make_settings(HaRestAlarm alarm) {
  HaSettings settings;
  settings.ha_rest_alarm = alarm;
  settings.notify_action = "notify.mobile_app_phone";
  settings.media_player =
      home_assistant::EntityOption{.entity_id = "media_player.living_room", .name = "Living room speaker"};
  return settings;
}

RestAlarmView make_view(const HaSettings& settings, HaStatus status = HaStatus::connected,
                        RestAlarmTest test = RestAlarmTest::idle, shared::Error error = shared::Error::remote_rejected,
                        std::string rest_alarm = "chime", bool has_server = true, int32_t stop_s = 10) {
  return home_assistant::make_rest_alarm_view(RestAlarmInput{.settings = settings,
                                                             .status = status,
                                                             .has_server = has_server,
                                                             .rest_alarm = std::move(rest_alarm),
                                                             .stop_s = stop_s,
                                                             .message = kMessage,
                                                             .test = test,
                                                             .test_error = error});
}

}  // namespace

TEST_CASE("rest_alarm_views: the message") {
  CHECK(home_assistant::make_rest_alarm_message("Shoulder press", 2) == kMessage);
}

TEST_CASE("rest_alarm_views: the row says the choice, or what is missing in warn") {
  const auto row = [](const HaSettings& settings, bool has_server = true, std::string_view rest_alarm = "chime") {
    return home_assistant::make_rest_alarm_row_value(settings, has_server, rest_alarm);
  };
  CHECK(row(HaSettings{}).text == "Off");
  CHECK_FALSE(row(HaSettings{}).is_warn);
  CHECK(row(make_settings(HaRestAlarm::notify)).text == "Notify");
  CHECK(row(make_settings(HaRestAlarm::speaker)).text == "Speaker");
  CHECK_FALSE(row(make_settings(HaRestAlarm::speaker)).is_warn);
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  CHECK(row(settings, false).text == "Not paired");
  CHECK(row(settings, false).is_warn);
  CHECK(row(settings, false, "off").text == "No sound");
  CHECK(row(settings, false, "off").is_warn);
  settings.media_player.reset();
  CHECK(row(settings, false, "off").text == "No speaker");
  settings.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.kitchen", .name = "Kitchen"}};
  CHECK(row(settings, false, "off").text == "No sound");  // the Alarm speaker plays without a Media player
  CHECK(row(make_settings(HaRestAlarm::notify), false, "off").text == "Notify");  // a push needs neither
  settings = make_settings(HaRestAlarm::notify);
  settings.notify_action.reset();
  CHECK(row(settings).text == "No Notify action");
  CHECK(row(settings).is_warn);
}

TEST_CASE("rest_alarm_views: speaker") {
  const RestAlarmView view = make_view(make_settings(HaRestAlarm::speaker));
  CHECK(view.title == "Rest alarm on Home Assistant");
  CHECK(view.choices == std::vector<std::string>{"Off", "Notify", "Speaker"});
  CHECK(view.selected == 2);
  CHECK(view.line == "Played on Living room speaker when a rest runs out.");
  CHECK_FALSE(view.is_line_warn);
  CHECK(view.pick_action.empty());
  CHECK(view.has_speaker_row);
  CHECK(view.speaker_label == "Alarm speakers");
  CHECK(view.speaker_value == "Same as media player");
  CHECK(view.has_message);
  CHECK(view.message_label == "Sound");
  CHECK(view.message ==
        "Chime, 10 s");
  CHECK(view.has_test);
  CHECK(view.test_action == "Send test");
  CHECK(view.test_result.empty());
  CHECK(view.log_in_line.empty());
  CHECK(view.cant_reach.empty());
}

TEST_CASE("rest_alarm_views: an Alarm speaker of its own plays, and the test names it") {
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.kitchen", .name = "Kitchen"}};
  RestAlarmView view = make_view(settings);
  CHECK(view.speaker_value == "Kitchen");
  CHECK(view.line == "Played on Kitchen when a rest runs out.");
  view = make_view(settings, HaStatus::connected, RestAlarmTest::sent);
  CHECK(view.test_result == "Sent to Kitchen. Nothing heard? The speaker may not reach the server.");
  CHECK_FALSE(make_view(make_settings(HaRestAlarm::notify)).has_speaker_row);  // Speaker only
  CHECK_FALSE(make_view(make_settings(HaRestAlarm::off)).has_speaker_row);
}

TEST_CASE("rest_alarm_views: the Alarm speaker's picker names the player Same as media player stands for") {
  const auto player = home_assistant::EntityOption{.entity_id = "media_player.lr", .name = "Living room speaker"};
  home_assistant::PickerSpec spec = home_assistant::make_alarm_speaker_picker_spec(player);
  CHECK(spec.title == "Alarm speakers");
  CHECK(spec.is_multi);
  CHECK_FALSE(spec.has_player_state_filter);  // ACTIVE would hide a ticked idle speaker
  CHECK(spec.max_ticked == home_assistant::kMaxAlarmSpeakers);
  CHECK(spec.full_line == "8 speakers at most. Untick one to tick another.");
  CHECK(spec.pinned_label == std::optional<std::string>("Same as media player"));
  CHECK(spec.pinned_detail == "Living room speaker");
  spec = home_assistant::make_alarm_speaker_picker_spec(std::nullopt);
  CHECK(spec.pinned_label == std::optional<std::string>("None"));
  CHECK(spec.pinned_detail == "None set");
}

TEST_CASE("rest_alarm_views: speaker's sound names the record's sound and its ring") {
  const auto sound = [](std::string rest_alarm, int32_t stop_s) {
    return make_view(make_settings(HaRestAlarm::speaker), HaStatus::connected, RestAlarmTest::idle,
                     shared::Error::remote_rejected, std::move(rest_alarm), true, stop_s)
        .message;
  };
  CHECK(sound("triple_beep", 5) == "Triple beep, 5 s");
  CHECK(sound("bell", 30) == "Bell, 30 s");
  CHECK(sound("pulse", 10) == "Pulse, 10 s");
  CHECK(sound("", 10) == "Chime, 10 s");      // absent: Chime, as the web reads it
}

TEST_CASE("rest_alarm_views: speaker without a player, a sound or a server") {
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.media_player.reset();
  RestAlarmView view = make_view(settings);
  CHECK(view.line == "Pick an Alarm speaker first. Nothing is sent without one.");
  CHECK(view.is_line_warn);
  CHECK(view.speaker_value == "None");
  CHECK(view.pick_action.empty());  // the Alarm speaker row is the picker
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
  view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::connected, RestAlarmTest::idle,
                   shared::Error::remote_rejected, "off");
  CHECK(view.line == "Pick a sound in the web app's REST ALARM first. Nothing is played without one.");
  CHECK(view.is_line_warn);
  CHECK(view.pick_action.empty());  // picked on the web
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
  view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::connected, RestAlarmTest::idle,
                   shared::Error::remote_rejected, "chime", false);
  CHECK(view.line == "Pair with the server first. Nothing is played without it.");
  CHECK(view.is_line_warn);
  CHECK(view.pick_action == "Pair with server");
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
}

TEST_CASE("rest_alarm_views: notify, and without an action") {
  HaSettings settings = make_settings(HaRestAlarm::notify);
  RestAlarmView view = make_view(settings);
  CHECK(view.selected == 1);
  CHECK(view.line == "Sent to Phone when a rest runs out.");
  CHECK(view.has_notify_row);  // owner 2026-12-29: the Notify action here, as Alarm speakers for Speaker
  CHECK(view.notify_label == "Notify action");
  CHECK(view.notify_value == "Phone");
  CHECK_FALSE(view.has_speaker_row);
  CHECK(view.has_message);
  CHECK(view.message_label == "Message");
  CHECK(view.message == kMessage);
  settings.notify_action.reset();
  view = make_view(settings);
  CHECK(view.line == "Pick a Notify action first. Nothing is sent without one.");
  CHECK(view.is_line_warn);
  CHECK(view.pick_action.empty());  // the row above is the picker
  CHECK(view.notify_value == "None");
  CHECK_FALSE(view.has_message);
}

TEST_CASE("rest_alarm_views: off") {
  const RestAlarmView view = make_view(HaSettings{});
  CHECK(view.selected == 0);
  CHECK(view.line == "Nothing is sent to Home Assistant.");
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
}

TEST_CASE("rest_alarm_views: unreachable and logged out keep the choice, without SEND TEST") {
  RestAlarmView view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::unreachable);
  CHECK(view.cant_reach == "Can't reach Home Assistant. No alarm is sent until it's back.");
  CHECK(view.line == "Played on Living room speaker when a rest runs out.");
  CHECK(view.has_message);
  CHECK_FALSE(view.has_test);
  view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::logged_out);
  CHECK(view.log_in_line == "Log in to Home Assistant first");
  CHECK(view.log_in_action == "Log in");
  CHECK(view.cant_reach.empty());
  CHECK_FALSE(view.has_test);
  CHECK_FALSE(make_view(make_settings(HaRestAlarm::speaker), HaStatus::connecting).has_test);
}

TEST_CASE("rest_alarm_views: SEND TEST's sending, sent and why not") {
  const HaSettings settings = make_settings(HaRestAlarm::notify);
  RestAlarmView view = make_view(settings, HaStatus::connected, RestAlarmTest::sending);
  CHECK(view.test_action == "Sending…");
  CHECK(view.is_test_busy);
  view = make_view(settings, HaStatus::connected, RestAlarmTest::sent);
  CHECK(view.test_result == "Sent.");
  CHECK_FALSE(view.is_test_result_warn);
  // Speaker: Home Assistant took it; only the player fetches the sound.
  view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::connected, RestAlarmTest::sent);
  CHECK(view.test_result == "Sent to Living room speaker. Nothing heard? The speaker may not reach the server.");
  CHECK_FALSE(view.is_test_result_warn);
  view = make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::remote_rejected);
  CHECK(view.test_result == "Home Assistant couldn't run it");
  CHECK(view.is_test_result_warn);
  CHECK(make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::timed_out).test_result ==
        "Home Assistant didn't answer");
  CHECK(make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::network_unreachable)
            .test_result == "Can't reach Home Assistant");
  CHECK(make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::input_invalid).test_result ==
        "Home Assistant couldn't run it");
}

TEST_CASE("rest_alarm_views: the sounds' names") {
  using home_assistant::RestAlarmSound;
  CHECK(home_assistant::get_sound_text(RestAlarmSound::chime) == "Chime");
  CHECK(home_assistant::get_sound_text(RestAlarmSound::pulse) == "Pulse");
  CHECK(home_assistant::get_sound_text(RestAlarmSound::bell) == "Bell");
  CHECK(home_assistant::get_sound_text(RestAlarmSound::triple_beep) == "Triple beep");
}

TEST_CASE("rest_alarm_views: choices and the record's values") {
  for (const HaRestAlarm alarm : {HaRestAlarm::off, HaRestAlarm::notify, HaRestAlarm::speaker}) {
    CHECK(home_assistant::to_rest_alarm(home_assistant::to_rest_alarm_choice(alarm)) == alarm);
  }
  CHECK(home_assistant::to_rest_alarm(7) == HaRestAlarm::off);
}

// Several Alarm speakers (owner 2026-12-29): the row counts them, the lines name them all, sorted as the picker.
TEST_CASE("rest_alarm_views: several Alarm speakers") {
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {{.entity_id = "media_player.kitchen", .name = "Kitchen speaker"},
                                  {.entity_id = "media_player.bedroom", .name = "Bedroom speaker"}};
  RestAlarmView view = make_view(settings);
  CHECK(view.speaker_value == "2 speakers");
  CHECK(view.line == "Played on Bedroom speaker and Kitchen speaker when a rest runs out.");
  settings.rest_alarm_speakers.push_back({.entity_id = "media_player.bathroom", .name = "Bathroom speaker"});
  view = make_view(settings, HaStatus::connected, RestAlarmTest::sent);
  CHECK(view.speaker_value == "3 speakers");
  CHECK(view.test_result ==
        "Sent to Bathroom speaker, Bedroom speaker and Kitchen speaker. Nothing heard? The speakers may not reach the "
        "server.");  // two and up: the speakers
  // A test still ringing names the speakers it plays on, whatever the choice is now.
  RestAlarmInput input{.settings = settings, .status = HaStatus::connected, .has_server = true, .rest_alarm = "chime",
                       .stop_s = 10, .message = kMessage, .test = RestAlarmTest::playing,
                       .test_names = "Office", .test_count = 1};
  view = home_assistant::make_rest_alarm_view(input);
  CHECK(view.test_result == "Playing on Office. Nothing heard? The speaker may not reach the server.");
  CHECK(home_assistant::make_speaker_names({}).empty());
}

// GLOSSARY "Stop test": SEND TEST, Sending…, STOP TEST while the sound rings, then Stopped. or Sent to ….
TEST_CASE("rest_alarm_views: stop test") {
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  RestAlarmView view = make_view(settings, HaStatus::connected, RestAlarmTest::sending);
  CHECK(view.test_action == "Sending…");
  CHECK(view.is_test_busy);
  CHECK_FALSE(view.is_test_stop);
  view = make_view(settings, HaStatus::connected, RestAlarmTest::playing);
  CHECK(view.test_action == "Stop test");
  CHECK(view.is_test_stop);
  CHECK_FALSE(view.is_test_busy);
  CHECK(view.test_result == "Playing on Living room speaker. Nothing heard? The speaker may not reach the server.");
  view = make_view(settings, HaStatus::connected, RestAlarmTest::stopped);
  CHECK(view.test_action == "Send test");
  CHECK_FALSE(view.is_test_stop);
  CHECK(view.test_result == "Stopped.");
  CHECK_FALSE(view.is_test_result_warn);
  // Notify has nothing to stop.
  view = make_view(make_settings(HaRestAlarm::notify), HaStatus::connected, RestAlarmTest::playing);
  CHECK(view.test_action == "Send test");
  CHECK_FALSE(view.is_test_stop);
}
