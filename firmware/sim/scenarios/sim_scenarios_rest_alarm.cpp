// The rest alarm (task 6c-6b): Settings → TRAINING's Alarm stops after, Settings → HOME ASSISTANT → Rest alarm on
// Home Assistant (RestAlarm.dc.html) and the alarm at a rest's end, in the real app on the demo Home Assistant
// (logged in and paired unless said; the web's REST ALARM as the seed has it: Chime):
//   settings.alarm_stops_after        the Rest alarm group's stepper: 10 s, + to 30 s (its end: no Never), stored in the settings record
//   settings.rest_alarm_row           the tab's Rest alarm row and the group's On Home Assistant: Not paired in warn
//   rest_alarm.speaker                `speaker`: SPEAKER, Alarm speaker Same as media player, Played on Living room
//                                     speaker…, SOUND Chime for 10 s, SEND TEST
//   rest_alarm.speaker_no_sound       `speaker, no sound`: the web's REST ALARM Off: the warn line, no SEND TEST
//   rest_alarm.speaker_no_server      `speaker, no server`: the warn line and PAIR WITH SERVER
//   rest_alarm.pair_with_server       PAIR WITH SERVER opens Settings → Server
//   rest_alarm.speaker_no_player      `speaker, no player`: Alarm speaker None, the warn line, no button
//   rest_alarm.speaker_own            `speaker, own speaker`: Alarm speakers Kitchen; SEND TEST plays there
//   rest_alarm.speakers_two           `speaker, two speakers`: Alarm speakers 2 speakers; the line names both; SEND
//                                     TEST plays on both in one play_media
//   rest_alarm.pick_speaker           the Alarm speakers picker of several (EntityPicker `multi`): Kitchen and
//                                     Bedroom ticked, the layer open, nothing saved yet (saved once at ×); Same as
//                                     media player unticks both
//   rest_alarm.pick_speaker_saved     × after ticking Kitchen and Bedroom: one save of both, the row says 2 speakers
//   rest_alarm.notify                 `notify`: Sent to Phone when a rest runs out.
//   rest_alarm.notify_no_action       `notify, no action`: the Notify action row None and the warn line
//   rest_alarm.off                    `off`: Nothing is sent to Home Assistant.
//   rest_alarm.unreachable            `unreachable`: the warn line on top, the choice kept, no SEND TEST
//   rest_alarm.logged_out             `logged out`: the line and LOG IN on top, the choice kept
//   rest_alarm.test_playing           `test playing`: SEND TEST answered: STOP TEST, Playing on …
//   rest_alarm.test_stopped           `test stopped`: STOP TEST: media_stop on the speaker, Stopped.
//   rest_alarm.test_sent              `test sent`: SEND TEST, one play_media of the sound, STOP TEST while it rings,
//                                     then Sent to … once Alarm stops after is over
//   session.rest_alarm                Speaker on: the rest runs out, one play_media of the sound on the server as
//                                     an announcement; the next rest cut short by a set sends nothing
//   session.rest_alarm_home           the rest runs out with HOME showing: one play_media; back, not again (R56)
//   session.rest_alarm_plus_minute    +1 MIN: nothing at the first end, one at the longer rest's end
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_home_assistant.h"
#include "history/model/training_settings.h"
#include "history/service/training_store.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/service/ha_service.h"
#include "journal/model/record.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "ui_kit/icons.h"

namespace sim {
namespace {

constexpr int64_t kAnswerMs = 400;  // the demo's reply (300 ms) and the jobs after it

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("rest alarm: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

void settle(int64_t ms = 20) {
  advance_sim_app(ms);
  lv_obj_update_layout(lv_screen_active());
}

bool tap(std::string_view text, int64_t ms = 20) {
  if (!tap_sim_text(text)) {
    expect(false, "no '" + std::string(text) + "' to tap");
    return false;
  }
  settle(ms);
  return true;
}

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

void check_tab(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_tab_layout(what);
}

home_assistant::EntityOption make_option(std::string_view entity_id, std::string_view name) {
  home_assistant::EntityOption option;
  option.entity_id = entity_id;
  option.name = name;
  return option;
}

struct Choice {
  home_assistant::HaRestAlarm alarm = home_assistant::HaRestAlarm::speaker;
  bool has_player = true;  // the living room speaker
  bool has_notify = true;  // notify.mobile_app_phone
  int speakers = 0;  // the Alarm speakers: 1 the kitchen, 2 the kitchen and the bedroom
};

journal::Record make_ha_settings(const Choice& choice) {
  home_assistant::HaSettings settings;
  if (choice.has_player) settings.media_player = make_option("media_player.living_room", "Living room speaker");
  if (choice.has_notify) settings.notify_action = "notify.mobile_app_phone";
  if (choice.speakers >= 1) settings.rest_alarm_speakers.push_back(make_option("media_player.kitchen", "Kitchen"));
  if (choice.speakers >= 2) settings.rest_alarm_speakers.push_back(make_option("media_player.bedroom", "Bedroom"));
  settings.ha_rest_alarm = choice.alarm;
  journal::Record record;
  record.id = *journal::RecordId::parse_hex(home_assistant::kHaSettingsId);
  record.kind = journal::RecordKind::ha_settings;
  record.changed_at_ms = 1;
  record.data = home_assistant::encode_ha_settings(settings);
  return record;
}

// The settings record with the web's REST ALARM as given.
journal::Record make_training_settings(std::string_view rest_alarm) {
  history::TrainingSettings settings = history::make_seed_settings();
  settings.other_keys = R"({"rest_alarm":")" + std::string(rest_alarm) + R"("})";
  journal::Record record;
  record.id = settings.id;
  record.kind = journal::RecordKind::settings;
  record.changed_at_ms = 1;
  record.data = history::encode_settings_data(settings);
  return record;
}

struct Start {
  bool is_logged_in = true;
  bool is_reachable = true;
  bool is_paired = true;  // the server's address (the Speaker's sound comes from it)
  std::string rest_alarm;  // the web's REST ALARM; empty: the seed's (none, read as Chime)
  Choice choice = {};
};

void start(const Start& start) {
  AppStart app{.sync = {.is_paired = start.is_paired, .is_acked = start.is_paired},
               .ha = {.is_logged_in = start.is_logged_in, .is_reachable = start.is_reachable}};
  app.extra_records.push_back(make_ha_settings(start.choice));
  if (!start.rest_alarm.empty()) app.extra_records.push_back(make_training_settings(start.rest_alarm));
  start_sim_app(app);
}

void wait_unreachable() {
  const auto status = [] { return get_sim_ha_service()->get_status(); };
  for (int step = 0; step < 400 && status() != home_assistant::HaStatus::unreachable; ++step) advance_sim_app(50);
  settle();
  expect(status() == home_assistant::HaStatus::unreachable, "Home Assistant is not unreachable");
}

// SETTINGS → Rest alarm (a group, GLOSSARY "Settings group"): Alarm stops after, On Home Assistant.
void open_ha_section() {
  tap("SETTINGS");
  tap("Rest alarm");
}

void open_page(const Start& start_with) {
  start(start_with);
  open_ha_section();
  tap("On Home Assistant", 100);
  expect_text("Rest alarm on Home Assistant");
}

size_t count_media_posts(std::string_view service) {
  size_t count = 0;
  for (const std::string& post : get_sim_home_assistant()->get_media_posts()) {
    count += post.starts_with(std::string(service) + " ") ? 1 : 0;
  }
  return count;
}

// ---- Settings ----

// The Rest alarm group's first row: its stepper's - (0) and + (2). The group page's column: rows, notice.
void tap_alarm_step(int32_t button) {
  lv_obj_t* list = lv_obj_get_child(lv_screen_active(), 2);
  lv_obj_t* row = lv_obj_get_child(lv_obj_get_child(list, 0), 0);
  lv_obj_t* stepper = lv_obj_get_child(lv_obj_get_child(row, 1), 0);
  lv_obj_send_event(lv_obj_get_child(stepper, button), LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
}

void open_alarm_stops_after() {
  start({});
  open_ha_section();
  expect_text("Alarm stops after");
  expect_text("10 s");
  tap_alarm_step(2);
  expect_text("30 s");
  expect_no_text("Never");  // owner 2026-12-28: "the never should not be an option"
  advance_sim_app(1'600);  // the write after the last tap
  settle();
  expect(get_sim_training()->get_state().settings.rest_alarm_stop_s == 30, "30 s is not stored");
  check_page("settings alarm stops after");
}

void open_rest_alarm_row() {
  start({.is_paired = false});
  tap("SETTINGS");
  expect_text("Rings 10 s · Not paired");  // the tab's Rest alarm row, in warn
  check_tab("settings rest alarm row tab");
  tap("Rest alarm");
  expect_text("On Home Assistant");
  expect_text("Not paired");
  check_page("settings rest alarm row");
}

// ---- The page ----

constexpr std::string_view kSoundLine =
    "Chime, 10 s";

void open_speaker() {
  open_page({});
  expect_text("Alarm speakers");
  expect_text("Same as media player");
  expect_text("Played on Living room speaker when a rest runs out.");
  expect_text("Sound");
  expect_text(kSoundLine);
  expect_no_text("Message");
  expect_no_text("Voice");
  expect_text("Send test");
  check_page("rest alarm speaker");
}

void open_speaker_no_sound() {
  open_page({.rest_alarm = "off"});
  expect_text("Pick a sound in the web app's REST ALARM first. Nothing is played without one.");
  expect_no_text("Send test");
  expect_no_text("Sound");
  check_page("rest alarm no sound");
}

void open_speaker_no_server() {
  open_page({.is_paired = false});
  expect_text("Pair with the server first. Nothing is played without it.");
  expect_no_text("Send test");
  expect_text("Pair with server");
  check_page("rest alarm no server");
}

void open_speaker_pair_with_server() {
  open_page({.is_paired = false});
  tap("Pair with server", 100);
  expect_no_text("Rest alarm on Home Assistant");
  expect_text("Address");
}

void open_speaker_no_player() {
  open_page({.choice = {.has_player = false}});
  expect_text("Pick an Alarm speaker first. Nothing is sent without one.");
  expect_text("Alarm speakers");
  expect_text("None");
  expect_no_text("Send test");
  check_page("rest alarm no player");
}

void open_speaker_own() {
  open_page({.choice = {.speakers = 1}});
  expect_text("Kitchen");
  expect_text("Played on Kitchen when a rest runs out.");
  tap("Send test", 20);
  settle(kAnswerMs);
  const std::vector<std::string>& posts = get_sim_home_assistant()->get_media_posts();
  expect(count_media_posts("play_media") == 1, "SEND TEST did not send one play_media");
  expect(!posts.empty() && posts[0].find(R"("entity_id":"media_player.kitchen")") != std::string::npos,
         "SEND TEST did not play on the Alarm speaker");
  advance_sim_app(3'000);  // the test's 3 s
  settle();
  expect_text("Sent to Kitchen. Nothing heard? The speaker may not reach the server.");
  check_page("rest alarm own speaker");
}

void open_speakers_two() {
  open_page({.choice = {.speakers = 2}});
  expect_text("2 speakers");
  expect_text("Played on Bedroom and Kitchen when a rest runs out.");
  tap("Send test", 20);
  settle(kAnswerMs);
  const std::vector<std::string>& posts = get_sim_home_assistant()->get_media_posts();
  expect(count_media_posts("play_media") == 1, "SEND TEST did not send one play_media");
  expect(!posts.empty() &&
             posts[0].find(R"("entity_id":["media_player.kitchen","media_player.bedroom"])") != std::string::npos,
         "SEND TEST did not play on both Alarm speakers");
  advance_sim_app(10'000);
  settle();
  check_page("rest alarm two speakers");
}

std::vector<std::string> get_stored_speakers() {
  std::vector<std::string> ids;
  for (const home_assistant::EntityOption& speaker :
       home_assistant::read_ha_settings(get_sim_training()->get_state().ha_settings).rest_alarm_speakers) {
    ids.emplace_back(speaker.entity_id);
  }
  return ids;
}

void open_pick_speaker() {
  open_page({});
  tap("Alarm speakers", kAnswerMs);
  expect_text("Kitchen");
  expect_text("Living room speaker");
  expect_no_text("Active");  // no segments: a ticked idle speaker never hides
  tap("Kitchen", 200);
  expect_text("Same as media player");  // the layer stays open
  tap("Same as media player", 200);
  tap("Kitchen", 200);
  tap("Bedroom", 200);
  // One record for one choice (code review 2026-12-29): nothing saved while the layer is open.
  expect(get_stored_speakers().empty(), "a tick was saved before the layer closed");
  // The shot: the picker open, both ticked.
  check_page("rest alarm pick speakers");
}

void open_pick_speaker_saved() {
  open_pick_speaker();
  tap(ui_kit::kIconClose, kAnswerMs);
  expect_no_text("Same as media player");  // the layer is closed
  expect(get_stored_speakers() == std::vector<std::string>{"media_player.kitchen", "media_player.bedroom"},
         "Kitchen and Bedroom are not stored after ×");
  expect_text("2 speakers");
  check_page("rest alarm pick speakers saved");
}

void open_test_playing() {
  open_page({});
  tap("Send test", 20);
  settle(kAnswerMs);
  expect_text("Stop test");
  expect_text("Playing on Living room speaker. Nothing heard? The speaker may not reach the server.");
  check_page("rest alarm test playing");
}

void open_test_stopped() {
  open_page({});
  tap("Send test", 20);
  settle(kAnswerMs);
  advance_sim_app(2'000);
  settle();
  tap("Stop test", 100);
  expect(count_media_posts("media_stop") >= 1, "STOP TEST sent no media_stop");
  const std::vector<std::string>& posts = get_sim_home_assistant()->get_media_posts();
  expect(!posts.empty() && posts.back().find(R"("entity_id":"media_player.living_room")") != std::string::npos,
         "STOP TEST did not stop the speaker");
  expect_text("Stopped.");
  expect_text("Send test");
  advance_sim_app(30'000);
  settle();
  expect(count_media_posts("play_media") == 1, "STOP TEST sent a test again");
  check_page("rest alarm test stopped");
}

void open_notify() {
  open_page({.choice = {.alarm = home_assistant::HaRestAlarm::notify}});
  expect_text("Sent to Phone when a rest runs out.");
  expect_text("Notify action");
  expect_text("Phone");
  expect_text("Message");
  expect_no_text("Sound");
  expect_text("Send test");
  check_page("rest alarm notify");
}

void open_notify_no_action() {
  open_page({.choice = {.alarm = home_assistant::HaRestAlarm::notify, .has_notify = false}});
  expect_text("Pick a Notify action first. Nothing is sent without one.");
  expect_text("Notify action");  // owner 2026-12-29: its row here, the picker (no button)
  expect_text("None");
  expect_no_text("Pick notify action");
  check_page("rest alarm no action");
}

void open_off() {
  open_page({.choice = {.alarm = home_assistant::HaRestAlarm::off}});
  expect_text("Nothing is sent to Home Assistant.");
  expect_no_text("Message");
  check_page("rest alarm off");
}

void open_unreachable() {
  start({.is_reachable = false});
  wait_unreachable();
  open_ha_section();
  tap("On Home Assistant", 100);
  expect_text("Can't reach Home Assistant. No alarm is sent until it's back.");
  expect_text("Played on Living room speaker when a rest runs out.");
  expect_no_text("Send test");
  check_page("rest alarm unreachable");
}

void open_logged_out() {
  open_page({.is_logged_in = false});
  expect_text("Log in to Home Assistant first");
  expect_text("Log in");
  expect_text("Played on Living room speaker when a rest runs out.");
  expect_no_text("Send test");
  check_page("rest alarm logged out");
}

void open_test_sent() {
  open_page({});
  tap("Send test", 20);
  expect_text("Sending…");
  settle(kAnswerMs);
  expect(count_media_posts("play_media") == 1, "SEND TEST did not send one play_media");
  const std::vector<std::string>& posts = get_sim_home_assistant()->get_media_posts();
  // A short test (owner 2026-12-29): 3 s, not Alarm stops after's 10 s.
  expect(!posts.empty() && posts[0].find("http://192.168.8.178:8787/api/v1/sounds/chime/3.wav") != std::string::npos,
         "SEND TEST did not play the sound for 3 s");
  expect_text("Stop test");  // while it rings
  advance_sim_app(2'000);
  settle();
  expect_text("Stop test");  // still ringing
  advance_sim_app(1'000);    // the test's 3 s
  settle();
  expect_text("Sent to Living room speaker. Nothing heard? The speaker may not reach the server.");
  expect_text("Send test");
  check_page("rest alarm test sent");
}

// ---- The alarm at a rest's end ----

void open_session_rest_alarm() {
  start({});
  tap("Routine B");
  tap("Log set 1");
  advance_sim_app(98'000);  // the rest (90 s) ran out
  settle();
  expect_text("+0:08");
  expect(count_media_posts("play_media") == 1,
         std::to_string(count_media_posts("play_media")) + " play_media at the rest's end, not 1");
  const std::vector<std::string>& posts = get_sim_home_assistant()->get_media_posts();
  if (!posts.empty()) {
    expect(posts[0].find(R"("entity_id":"media_player.living_room")") != std::string::npos &&
               posts[0].find("http://192.168.8.178:8787/api/v1/sounds/chime/10.wav") != std::string::npos &&
               posts[0].find(R"("announce":true)") != std::string::npos &&
               posts[0].find("tts") == std::string::npos,
           "the announcement is not the rest alarm sound on the living room speaker: " + posts[0]);
  }
  advance_sim_app(60'000);
  expect(count_media_posts("play_media") == 1, "the same rest sent again");
  // The next rest, cut short by the next set: nothing.
  tap("Log set 2");
  advance_sim_app(30'000);
  tap("Log set 3");
  advance_sim_app(30'000);
  settle();
  expect(count_media_posts("play_media") == 1, "a rest cut short sent an alarm");
}

// Ruling R56: the rest runs out while HOME shows: one alarm then; back on the session screen, not again.
void open_session_rest_alarm_home() {
  start({});
  tap("Routine B");
  tap("Log set 1");
  tap("HOME");
  expect_text("In progress");
  advance_sim_app(92'000);
  settle();
  expect(count_media_posts("play_media") == 1,
         std::to_string(count_media_posts("play_media")) + " play_media with HOME showing, not 1");
  tap("Routine B");
  advance_sim_app(20'000);
  settle();
  expect(count_media_posts("play_media") == 1, "the session screen sent the same rest again");
  expect_text("+0:22");
}

// +1 MIN during the rest: nothing at the first end (90 s), one at the new one (150 s).
void open_session_rest_alarm_plus_minute() {
  start({});
  tap("Routine B");
  tap("Log set 1");
  advance_sim_app(30'000);
  settle();
  tap("+1 min");
  advance_sim_app(62'000);  // past the first end
  settle();
  expect(count_media_posts("play_media") == 0, "an alarm at the rest's end before +1 MIN");
  advance_sim_app(60'000);  // past the new end
  settle();
  expect(count_media_posts("play_media") == 1,
         std::to_string(count_media_posts("play_media")) + " play_media at the longer rest's end, not 1");
}

}  // namespace

void add_sim_scenarios_rest_alarm(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings.alarm_stops_after", open_alarm_stops_after);
  add_sim_scenario(scenarios, "settings.rest_alarm_row", open_rest_alarm_row);
  add_sim_scenario(scenarios, "rest_alarm.speaker", open_speaker);
  add_sim_scenario(scenarios, "rest_alarm.speaker_no_sound", open_speaker_no_sound);
  add_sim_scenario(scenarios, "rest_alarm.speaker_no_server", open_speaker_no_server);
  add_sim_scenario(scenarios, "rest_alarm.pair_with_server", open_speaker_pair_with_server);
  add_sim_scenario(scenarios, "rest_alarm.speaker_no_player", open_speaker_no_player);
  add_sim_scenario(scenarios, "rest_alarm.speaker_own", open_speaker_own);
  add_sim_scenario(scenarios, "rest_alarm.speakers_two", open_speakers_two);
  add_sim_scenario(scenarios, "rest_alarm.pick_speaker", open_pick_speaker);
  add_sim_scenario(scenarios, "rest_alarm.pick_speaker_saved", open_pick_speaker_saved);
  add_sim_scenario(scenarios, "rest_alarm.notify", open_notify);
  add_sim_scenario(scenarios, "rest_alarm.notify_no_action", open_notify_no_action);
  add_sim_scenario(scenarios, "rest_alarm.off", open_off);
  add_sim_scenario(scenarios, "rest_alarm.unreachable", open_unreachable);
  add_sim_scenario(scenarios, "rest_alarm.logged_out", open_logged_out);
  add_sim_scenario(scenarios, "rest_alarm.test_playing", open_test_playing);
  add_sim_scenario(scenarios, "rest_alarm.test_stopped", open_test_stopped);
  add_sim_scenario(scenarios, "rest_alarm.test_sent", open_test_sent);
  add_sim_scenario(scenarios, "session.rest_alarm", open_session_rest_alarm);
  add_sim_scenario(scenarios, "session.rest_alarm_home", open_session_rest_alarm_home);
  add_sim_scenario(scenarios, "session.rest_alarm_plus_minute", open_session_rest_alarm_plus_minute);
}

}  // namespace sim
