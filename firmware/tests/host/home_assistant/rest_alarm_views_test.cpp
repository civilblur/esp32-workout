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
using home_assistant::RestAlarmPick;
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
  settings.ha_rest_alarm_voice = home_assistant::EntityOption{.entity_id = "tts.piper", .name = "Piper"};
  return settings;
}

RestAlarmView make_view(const HaSettings& settings, HaStatus status = HaStatus::connected,
                        RestAlarmTest test = RestAlarmTest::idle, shared::Error error = shared::Error::remote_rejected) {
  return home_assistant::make_rest_alarm_view(
      RestAlarmInput{.settings = settings, .status = status, .message = kMessage, .test = test, .test_error = error});
}

}  // namespace

TEST_CASE("rest_alarm_views: the message") {
  CHECK(home_assistant::make_rest_alarm_message("Shoulder press", 2) == kMessage);
}

TEST_CASE("rest_alarm_views: the row says the choice, or what is missing in warn") {
  const auto row = [](const HaSettings& settings) { return home_assistant::make_rest_alarm_row_value(settings); };
  CHECK(row(HaSettings{}).text == "Off");
  CHECK_FALSE(row(HaSettings{}).is_warn);
  CHECK(row(make_settings(HaRestAlarm::notify)).text == "Notify");
  CHECK(row(make_settings(HaRestAlarm::speaker)).text == "Speaker");
  CHECK_FALSE(row(make_settings(HaRestAlarm::speaker)).is_warn);
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.ha_rest_alarm_voice.reset();
  CHECK(row(settings).text == "No voice");
  CHECK(row(settings).is_warn);
  settings.media_player.reset();
  CHECK(row(settings).text == "No Music player");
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
  CHECK(view.line == "Spoken on Living room speaker when a rest runs out.");
  CHECK_FALSE(view.is_line_warn);
  CHECK(view.pick == RestAlarmPick::none);
  CHECK(view.has_voice);
  CHECK(view.voice_label == "Voice");
  CHECK(view.voice_value == "Piper");
  CHECK(view.voice_warn.empty());
  CHECK(view.has_message);
  CHECK(view.message_label == "Message");
  CHECK(view.message == kMessage);
  CHECK(view.has_test);
  CHECK(view.test_action == "Send test");
  CHECK(view.test_result.empty());
  CHECK(view.log_in_line.empty());
  CHECK(view.cant_reach.empty());
}

TEST_CASE("rest_alarm_views: speaker without a voice or a player") {
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.ha_rest_alarm_voice.reset();
  RestAlarmView view = make_view(settings);
  CHECK(view.voice_value == "None");
  CHECK(view.voice_warn == "Pick a voice. Nothing is sent without one.");
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
  settings = make_settings(HaRestAlarm::speaker);
  settings.media_player.reset();
  view = make_view(settings);
  CHECK(view.line == "Pick a Music player in Settings first. Nothing is sent without one.");
  CHECK(view.is_line_warn);
  CHECK(view.pick == RestAlarmPick::media_player);
  CHECK(view.pick_action == "Pick music player");
  CHECK(view.has_voice);
  CHECK_FALSE(view.has_message);
}

TEST_CASE("rest_alarm_views: notify, and without an action") {
  HaSettings settings = make_settings(HaRestAlarm::notify);
  RestAlarmView view = make_view(settings);
  CHECK(view.selected == 1);
  CHECK(view.line == "Sent to Phone when a rest runs out.");
  CHECK_FALSE(view.has_voice);
  CHECK(view.has_message);
  settings.notify_action.reset();
  view = make_view(settings);
  CHECK(view.line == "Pick a Notify action in Settings first. Nothing is sent without one.");
  CHECK(view.is_line_warn);
  CHECK(view.pick == RestAlarmPick::notify_action);
  CHECK(view.pick_action == "Pick notify action");
  CHECK_FALSE(view.has_message);
}

TEST_CASE("rest_alarm_views: off") {
  const RestAlarmView view = make_view(HaSettings{});
  CHECK(view.selected == 0);
  CHECK(view.line == "Nothing is sent to Home Assistant.");
  CHECK_FALSE(view.has_voice);
  CHECK_FALSE(view.has_message);
  CHECK_FALSE(view.has_test);
}

TEST_CASE("rest_alarm_views: unreachable and logged out keep the choice, without SEND TEST") {
  RestAlarmView view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::unreachable);
  CHECK(view.cant_reach == "Can't reach Home Assistant. No alarm is sent until it's back.");
  CHECK(view.voice_value == "Piper");
  CHECK(view.has_message);
  CHECK_FALSE(view.has_test);
  view = make_view(make_settings(HaRestAlarm::speaker), HaStatus::logged_out);
  CHECK(view.log_in_line == "Log in to Home Assistant first");
  CHECK(view.log_in_action == "Log in");
  CHECK(view.cant_reach.empty());
  CHECK(view.is_voice_dim);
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
  view = make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::remote_rejected);
  CHECK(view.test_result == "Home Assistant couldn't run it");
  CHECK(view.is_test_result_warn);
  CHECK(make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::timed_out).test_result ==
        "Home Assistant didn't answer");
  CHECK(make_view(settings, HaStatus::connected, RestAlarmTest::failed, shared::Error::network_unreachable)
            .test_result == "Can't reach Home Assistant");
}

TEST_CASE("rest_alarm_views: VOICE's picker") {
  const home_assistant::PickerSpec spec = home_assistant::make_voice_picker_spec();
  CHECK(spec.title == "Voice");
  REQUIRE(spec.domains.size() == 1);
  CHECK(spec.domains[0] == "tts");
  CHECK(spec.pinned_label == "None");
  CHECK_FALSE(spec.shows_states);
}

TEST_CASE("rest_alarm_views: choices and the record's values") {
  for (const HaRestAlarm alarm : {HaRestAlarm::off, HaRestAlarm::notify, HaRestAlarm::speaker}) {
    CHECK(home_assistant::to_rest_alarm(home_assistant::to_rest_alarm_choice(alarm)) == alarm);
  }
  CHECK(home_assistant::to_rest_alarm(7) == HaRestAlarm::off);
}
