// home_assistant::RestAlarmSender and the rest alarm's rules (home_assistant/service/rest_alarm_sender.h,
// model/rest_alarm.h; task 6c-6b, rulings R50, R53): rest end → one notify or one play_media of the rest alarm sound
// on the server; cancelled, HA down, no target, no server → none and nothing later; a send not answered in 10 s is
// dropped; the Speaker's media_stop follows Alarm stops after and only stops the sound; the notify path is redacted
// in the log.
#include "home_assistant/service/rest_alarm_sender.h"

#include <doctest/doctest.h>

#include <map>
#include <string>
#include <vector>

#include "fakes/fake_ha_connection.h"
#include "fakes/fake_scheduler.h"
#include "home_assistant/model/http_log.h"
#include "home_assistant/model/rest_alarm.h"

using home_assistant::HaRestAlarm;
using home_assistant::HaSettings;
using home_assistant::HaStatus;
using home_assistant::RestAlarmMissing;

namespace {

constexpr const char* kMessage = "Rest over. Shoulder press, set 2.";
constexpr const char* kNotifyPath = "/api/services/notify/mobile_app_phone";
constexpr const char* kServer = "http://192.168.8.178:8787";
constexpr const char* kAnnounceId = "http://192.168.8.178:8787/api/v1/sounds/bell/10.wav";

home_assistant::RestAlarmCall make_call(int32_t stop_s = 10, std::string rest_alarm = "bell") {
  return {.message = kMessage, .rest_alarm = std::move(rest_alarm), .stop_s = stop_s};
}

HaSettings make_settings(HaRestAlarm alarm) {
  HaSettings settings;
  settings.ha_rest_alarm = alarm;
  settings.notify_action = "notify.mobile_app_phone";
  settings.media_player = home_assistant::EntityOption{.entity_id = "media_player.living_room", .name = "Living room"};
  return settings;
}

struct Rig {
  FakeHaConnection connection;
  FakeScheduler scheduler;
  home_assistant::RestAlarmSender sender{connection, scheduler};
  std::string content_id;  // the Alarm speaker's, as HaMediaSource reports it
  std::string speaker = "media_player.living_room";  // the Alarm speaker watched now
  std::string server = kServer;  // the board's server address
  std::map<std::string, std::string, std::less<>> contents;  // other Alarm speakers' content ids
  std::vector<std::string> log;

  Rig() {
    connection.status = HaStatus::connected;
    sender.get_server_url = [this] { return server; };
    sender.get_speaker_content_id = [this](std::string_view entity_id) {
      if (const auto found = contents.find(entity_id); found != contents.end()) return found->second;
      return entity_id == speaker ? content_id : std::string();
    };
    sender.log = [this](std::string_view line) { log.emplace_back(line); };
  }

  void rest_over(const HaSettings& settings, std::string_view key = "set-1 1000", int64_t late_ms = 0,
                 int32_t stop_s = 10) {
    sender.on_rest_over(key, late_ms, settings, make_call(stop_s));
  }

  void answer(size_t index, shared::Result<std::vector<uint8_t>> result = std::vector<uint8_t>{}) {
    REQUIRE(index < connection.posts.size());
    auto on_done = std::move(connection.posts[index].on_done);
    REQUIRE(on_done);
    on_done(result);
  }

  size_t count_posts(std::string_view path) const {
    size_t count = 0;
    for (const auto& post : connection.posts) count += post.path == path ? 1 : 0;
    return count;
  }
};

}  // namespace

TEST_CASE("rest_alarm: what a choice still needs") {
  const auto missing = [](const HaSettings& settings, bool has_server, std::string_view rest_alarm = "bell") {
    return home_assistant::get_rest_alarm_missing(settings, has_server, rest_alarm);
  };
  HaSettings settings = make_settings(HaRestAlarm::off);
  CHECK(missing(settings, false, "off") == RestAlarmMissing::none);
  settings.ha_rest_alarm = HaRestAlarm::notify;
  CHECK(missing(settings, false, "off") == RestAlarmMissing::none);  // a push: no server, no sound
  settings.notify_action.reset();
  CHECK(missing(settings, true) == RestAlarmMissing::notify_action);
  settings = make_settings(HaRestAlarm::speaker);
  CHECK(missing(settings, true) == RestAlarmMissing::none);
  CHECK(missing(settings, true, "") == RestAlarmMissing::none);  // absent: Chime, as the web reads it
  CHECK(missing(settings, false) == RestAlarmMissing::server);
  CHECK(missing(settings, false, "off") == RestAlarmMissing::sound);  // the sound before the server
  settings.media_player.reset();  // all missing: the speaker first
  CHECK(missing(settings, false, "off") == RestAlarmMissing::speaker);
  settings.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.kitchen", .name = "Kitchen"}};
  CHECK(missing(settings, true) == RestAlarmMissing::none);  // the Alarm speaker plays without a Media player
}

TEST_CASE("rest_alarm: the speaker's sound is the record's rest alarm, absent or unknown Chime") {
  using home_assistant::RestAlarmSound;
  CHECK(home_assistant::get_speaker_sound("chime") == RestAlarmSound::chime);
  CHECK(home_assistant::get_speaker_sound("pulse") == RestAlarmSound::pulse);
  CHECK(home_assistant::get_speaker_sound("bell") == RestAlarmSound::bell);
  CHECK(home_assistant::get_speaker_sound("triple_beep") == RestAlarmSound::triple_beep);
  for (const char* other : {"", "gong", "Bell"}) {
    CAPTURE(other);
    CHECK(home_assistant::get_speaker_sound(other) == RestAlarmSound::chime);
  }
  for (const RestAlarmSound sound :
       {RestAlarmSound::chime, RestAlarmSound::pulse, RestAlarmSound::bell, RestAlarmSound::triple_beep}) {
    CHECK(home_assistant::get_speaker_sound(home_assistant::to_sound_name(sound)) == sound);
  }
}

TEST_CASE("rest_alarm: the sound's URL on the server rings for Alarm stops after") {
  using home_assistant::RestAlarmSound;
  CHECK(home_assistant::make_sound_url(kServer, RestAlarmSound::bell, 10) == kAnnounceId);
  CHECK(home_assistant::make_sound_url("http://workout.lan:8787/", RestAlarmSound::triple_beep, 5) ==
        "http://workout.lan:8787/api/v1/sounds/triple_beep/5.wav");
  CHECK(home_assistant::get_ring_seconds(5) == 5);
  CHECK(home_assistant::get_ring_seconds(30) == 30);
  CHECK(home_assistant::get_ring_seconds(0) == 30);  // out of range (never given): the longest ring
  // SEND TEST is short (owner 2026-12-29: "keep the test short only then like 3s or so"), never past Alarm stops after.
  CHECK(home_assistant::get_test_ring_seconds(10) == 3);
  CHECK(home_assistant::get_test_ring_seconds(30) == 3);
  CHECK(home_assistant::get_test_ring_seconds(2) == 2);
  CHECK(home_assistant::get_test_ring_seconds(0) == 3);
  CHECK(home_assistant::get_ring_seconds(-1) == 30);
  CHECK(home_assistant::get_ring_seconds(600) == 30);
  CHECK(home_assistant::make_sound_url(kServer, RestAlarmSound::chime, 0) ==
        "http://192.168.8.178:8787/api/v1/sounds/chime/30.wav");
}

TEST_CASE("rest_alarm: the announcement's bodies") {
  CHECK(home_assistant::encode_announce_body("media_player.living_room", kAnnounceId) ==
        R"({"entity_id":"media_player.living_room","media_content_id":"http://192.168.8.178:8787/api/v1/sounds/)"
        R"(bell/10.wav","media_content_type":"music","announce":true})");
  CHECK(home_assistant::encode_entity_body("media_player.living_room") == R"({"entity_id":"media_player.living_room"})");
  CHECK(home_assistant::is_announcement_id(kAnnounceId));
  CHECK_FALSE(home_assistant::is_announcement_id("http://192.168.1.20:8123/api/tts_proxy/abc123_en_-_tts.piper.mp3"));
  CHECK_FALSE(home_assistant::is_announcement_id("spotify:track:4uLU6hMCjMI75M1A2tKUQC"));
  CHECK_FALSE(home_assistant::is_announcement_id(""));
}

TEST_CASE("rest_alarm: rest end sends one notify call") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::notify));
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == kNotifyPath);
  CHECK(rig.connection.posts[0].json_body == R"({"message":"Rest over. Shoulder press, set 2."})");
  CHECK(rig.connection.posts[0].log_path == home_assistant::kNotifyLoggedPath);
  rig.answer(0);
  rig.rest_over(make_settings(HaRestAlarm::notify));  // the same rest seen again (the screen opened again)
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.size() == 1);  // and no stop: a push
  CHECK(rig.log == std::vector<std::string>{"rest alarm: notify sent"});
}

TEST_CASE("rest_alarm: rest end plays the rest alarm sound on the Media player, as an announcement") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::speaker));
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == home_assistant::kPlayMediaPath);
  CHECK(rig.connection.posts[0].json_body ==
        std::string(R"({"entity_id":"media_player.living_room","media_content_id":")") + kAnnounceId +
            R"(","media_content_type":"music","announce":true})");
  CHECK(rig.connection.posts[0].log_path.empty());  // the path holds nothing personal
}

TEST_CASE("rest_alarm: an Alarm speaker of its own plays the sound and gets the media_stop") {
  Rig rig;
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.kitchen", .name = "Kitchen"}};
  rig.rest_over(settings, "set-1 1000", 0, 5);
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == home_assistant::kPlayMediaPath);
  CHECK(rig.connection.posts[0].json_body ==
        std::string(R"({"entity_id":"media_player.kitchen","media_content_id":")") +
            "http://192.168.8.178:8787/api/v1/sounds/bell/5.wav" +
            R"(","media_content_type":"music","announce":true})");
  rig.answer(0);
  rig.speaker = "media_player.kitchen";
  rig.content_id = "http://192.168.8.178:8787/api/v1/sounds/bell/5.wav";
  rig.scheduler.advance_ms(5'000);
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
  CHECK(rig.connection.posts[1].json_body == R"({"entity_id":"media_player.kitchen"})");
}

TEST_CASE("rest_alarm: an Alarm speaker changed during the ring is not asked, nor stopped") {
  Rig rig;
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.kitchen", .name = "Kitchen"}};
  rig.speaker = "media_player.kitchen";
  rig.rest_over(settings, "set-1 1000", 0, 5);
  rig.answer(0);
  rig.content_id = kAnnounceId;
  rig.speaker = "media_player.living_room";  // picked another while it rings: it plays an announcement too
  rig.scheduler.advance_ms(5'000);
  CHECK(rig.connection.posts.size() == 1);  // no media_stop: neither entity's sound is known as the kitchen's
}

TEST_CASE("rest_alarm: a new rest sends again, the same one never") {
  Rig rig;
  const HaSettings settings = make_settings(HaRestAlarm::notify);
  rig.rest_over(settings, "set-1 1000");
  rig.rest_over(settings, "set-1 1000");
  rig.rest_over(settings, "set-2 99000");  // the next set's rest
  CHECK(rig.count_posts(kNotifyPath) == 2);
}

TEST_CASE("rest_alarm: cancelled or skipped sends nothing") {
  // A rest cut short by the next set never runs out: the session screen never calls on_rest_over for it. A rest that
  // ran out long ago (the screen opened later) is too late.
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::notify), "set-1 1000", home_assistant::kRestAlarmLateMs + 1);
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.empty());
  rig.rest_over(make_settings(HaRestAlarm::notify), "set-1 1000", 0);  // and not once it is seen again
  CHECK(rig.connection.posts.empty());
}

TEST_CASE("rest_alarm: off sends nothing") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::off));
  CHECK(rig.connection.posts.empty());
}

TEST_CASE("rest_alarm: HA down sends nothing, and nothing later") {
  for (const HaStatus status : {HaStatus::unreachable, HaStatus::connecting, HaStatus::logged_out}) {
    CAPTURE(static_cast<int>(status));
    Rig rig;
    rig.connection.status = status;
    rig.rest_over(make_settings(HaRestAlarm::speaker));
    rig.connection.set_status(HaStatus::connected);
    rig.scheduler.advance_ms(60'000);
    rig.rest_over(make_settings(HaRestAlarm::speaker));  // the same rest, seen again after the connect
    CHECK(rig.connection.posts.empty());
  }
}

TEST_CASE("rest_alarm: no target sends nothing") {
  Rig rig;
  HaSettings notify = make_settings(HaRestAlarm::notify);
  notify.notify_action.reset();
  rig.rest_over(notify, "a");
  HaSettings bad = make_settings(HaRestAlarm::notify);
  bad.notify_action = "notify.a/../b";  // never into the path
  rig.rest_over(bad, "b");
  HaSettings no_player = make_settings(HaRestAlarm::speaker);
  no_player.media_player.reset();
  rig.rest_over(no_player, "d");
  rig.sender.on_rest_over("e", 0, make_settings(HaRestAlarm::speaker), make_call(10, "off"));  // no sound
  rig.server.clear();  // no server address: the player could fetch no sound
  rig.rest_over(make_settings(HaRestAlarm::speaker), "g");
  CHECK(rig.connection.posts.empty());
  rig.rest_over(make_settings(HaRestAlarm::notify), "f");  // a push needs none
  CHECK(rig.connection.posts.size() == 1);
}

TEST_CASE("rest_alarm: a send not answered within 10 s is dropped") {
  Rig rig;
  std::vector<shared::Result<void>> results;
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10),
                       [&results](shared::Result<void> result) { results.push_back(result); });
  REQUIRE(rig.connection.posts.size() == 1);
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs - 1);
  CHECK(results.empty());
  rig.scheduler.advance_ms(1);
  REQUIRE(results.size() == 1);
  CHECK(results[0].error() == shared::Error::timed_out);
  rig.content_id = kAnnounceId;
  rig.answer(0);  // the late answer: the sound started late, so it is stopped at once
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
  rig.scheduler.advance_ms(60'000);
  CHECK(results.size() == 1);
  CHECK(rig.connection.posts.size() == 2);  // and no other stop follows
  CHECK(rig.log ==
        std::vector<std::string>{"rest alarm: dropped, no answer in 10 s", "rest alarm: late, sound stopped"});
}

TEST_CASE("rest_alarm: a late answer never stops a newer alarm's sound") {
  Rig rig;
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10), {});
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs);  // the first one dropped
  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-2 90000");  // a newer alarm, answered at once
  rig.answer(1);
  rig.content_id = kAnnounceId;  // the newer one plays
  rig.answer(0);                 // the first one's late answer
  CHECK(rig.connection.posts.size() == 2);  // no media_stop: the sound is the newer alarm's
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10), {});  // newer still, not answered
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs);
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10), {});
  rig.answer(2);  // the dropped one's late answer, while a newer send waits
  CHECK(rig.connection.posts.size() == 4);  // no media_stop
}

TEST_CASE("rest_alarm: a late answer leaves the music alone, and a late refusal does nothing") {
  Rig rig;
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10), {});
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs);
  rig.content_id = "spotify:track:4uLU6hMCjMI75M1A2tKUQC";  // the player kept the music's id
  rig.answer(0);
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(10), {});
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs);
  rig.content_id = kAnnounceId;
  rig.answer(1, std::unexpected(shared::Error::remote_rejected));
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.size() == 2);  // no media_stop
}

TEST_CASE("rest_alarm: the speaker's media_stop follows Alarm stops after") {
  for (const int32_t stop_s : {5, 10, 30}) {
    CAPTURE(stop_s);
    Rig rig;
    rig.rest_over(make_settings(HaRestAlarm::speaker), "set-1 1000", 0, stop_s);
    rig.answer(0);
    rig.content_id = kAnnounceId;  // still announcing
    rig.scheduler.advance_ms(static_cast<uint32_t>(stop_s) * 1000 - 1);
    CHECK(rig.connection.posts.size() == 1);
    rig.scheduler.advance_ms(1);
    REQUIRE(rig.connection.posts.size() == 2);
    CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
    CHECK(rig.connection.posts[1].json_body == R"({"entity_id":"media_player.living_room"})");
  }
}

TEST_CASE("rest_alarm: a tap on the board while it rings stops the sound") {
  Rig rig;
  int64_t touched_at_ms = -1'000'000;  // the scheduler's time of the last touch
  rig.sender.get_touch_idle_ms = [&rig, &touched_at_ms] {
    return static_cast<int64_t>(rig.scheduler.get_now_ms()) - touched_at_ms;
  };
  touched_at_ms = static_cast<int64_t>(rig.scheduler.get_now_ms());  // the set just logged as the rest ran out
  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-1 1000", 0, 30);
  rig.answer(0);
  rig.content_id = kAnnounceId;
  rig.scheduler.advance_ms(2'000);
  CHECK(rig.connection.posts.size() == 1);  // that touch was before the sound
  touched_at_ms = static_cast<int64_t>(rig.scheduler.get_now_ms());  // a tap
  rig.scheduler.advance_ms(home_assistant::kRingCheckMs);
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.size() == 2);  // once
  CHECK(rig.log.back() == "rest alarm: sound stopped by a tap");
}

TEST_CASE("rest_alarm: media_stop only while the announcement plays, and only connected") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-1 1000", 0, 10);
  rig.answer(0);
  rig.content_id = "spotify:track:4uLU6hMCjMI75M1A2tKUQC";  // the music came back: left alone
  rig.scheduler.advance_ms(10'000);
  CHECK(rig.connection.posts.size() == 1);

  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-2 90000", 0, 10);
  rig.answer(1);
  rig.content_id = "http://192.168.8.178:8787/api/v1/sounds/bell/10.wav";
  rig.connection.status = HaStatus::unreachable;  // gone meanwhile: nothing waits for the connect
  rig.scheduler.advance_ms(10'000);
  rig.connection.status = HaStatus::connected;
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.size() == 2);
}

TEST_CASE("rest_alarm: send test answers done or why") {
  Rig rig;
  std::vector<shared::Result<void>> results;
  const auto record = [&results](shared::Result<void> result) { results.push_back(result); };
  rig.sender.send_test(make_settings(HaRestAlarm::notify), make_call(10), record);
  rig.answer(0);
  rig.sender.send_test(make_settings(HaRestAlarm::notify), make_call(10), record);
  rig.answer(1, std::unexpected(shared::Error::remote_rejected));
  rig.sender.send_test(make_settings(HaRestAlarm::off), make_call(10), record);
  rig.connection.status = HaStatus::logged_out;
  rig.sender.send_test(make_settings(HaRestAlarm::notify), make_call(10), record);
  rig.connection.status = HaStatus::unreachable;
  rig.sender.send_test(make_settings(HaRestAlarm::notify), make_call(10), record);
  REQUIRE(results.size() == 5);
  CHECK(results[0].has_value());
  CHECK(results[1].error() == shared::Error::remote_rejected);
  CHECK(results[2].error() == shared::Error::not_found);
  CHECK(results[3].error() == shared::Error::auth_rejected);
  CHECK(results[4].error() == shared::Error::network_unreachable);
  rig.scheduler.advance_ms(60'000);
  CHECK(results.size() == 5);  // each once: the answer, not the time limit too
}

TEST_CASE("rest_alarm: the log never holds the action, an entity or the message") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::notify), "a");
  rig.answer(0, std::unexpected(shared::Error::remote_rejected));
  rig.rest_over(make_settings(HaRestAlarm::speaker), "b");
  rig.answer(1);
  rig.content_id = kAnnounceId;
  rig.scheduler.advance_ms(10'000);
  REQUIRE(rig.log.size() == 3);
  for (const std::string& line : rig.log) {
    CAPTURE(line);
    CHECK(line.find("mobile_app") == std::string::npos);
    CHECK(line.find("phone") == std::string::npos);
    CHECK(line.find("living_room") == std::string::npos);
    CHECK(line.find("192.168") == std::string::npos);
    CHECK(line.find("bell") == std::string::npos);
    CHECK(line.find("Shoulder") == std::string::npos);
  }
  CHECK(rig.log[0] == "rest alarm: notify not sent (remote_rejected)");
}

TEST_CASE("rest_alarm: an answer after the sender is freed does nothing") {
  FakeHaConnection connection;
  FakeScheduler scheduler;
  connection.status = HaStatus::connected;
  int done_count = 0;
  {
    home_assistant::RestAlarmSender sender{connection, scheduler};
    sender.get_server_url = [] { return std::string(kServer); };
    sender.send_test(make_settings(HaRestAlarm::speaker), make_call(5), [&done_count](shared::Result<void>) {
      ++done_count;
    });
  }
  REQUIRE(connection.posts.size() == 1);
  connection.posts[0].on_done(std::vector<uint8_t>{});
  scheduler.advance_ms(60'000);
  CHECK(done_count == 0);
}

TEST_CASE("rest_alarm: the bodies name several speakers as a list") {
  const std::vector<std::string> two{"media_player.kitchen", "media_player.bedroom"};
  CHECK(home_assistant::encode_announce_body(two, kAnnounceId) ==
        std::string(R"({"entity_id":["media_player.kitchen","media_player.bedroom"],"media_content_id":")") +
            kAnnounceId + R"(","media_content_type":"music","announce":true})");
  CHECK(home_assistant::encode_entity_body(two) == R"({"entity_id":["media_player.kitchen","media_player.bedroom"]})");
  CHECK(home_assistant::encode_entity_body(std::vector<std::string>{}).empty());
  CHECK(home_assistant::encode_announce_body(std::vector<std::string>{}, kAnnounceId).empty());
}

// Several Alarm speakers (owner 2026-12-29): one play_media naming them all; at Alarm stops after, media_stop to
// those still playing the sound only.
TEST_CASE("rest_alarm: several Alarm speakers play at once, each stopped only while it plays the sound") {
  Rig rig;
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {{.entity_id = "media_player.kitchen", .name = "Kitchen"},
                                  {.entity_id = "light.desk", .name = "Not a player"},
                                  {.entity_id = "media_player.bedroom", .name = "Bedroom"},
                                  {.entity_id = "media_player.hall", .name = "Hall"}};
  rig.rest_over(settings, "set-1 1000", 0, 10);
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].json_body ==
        std::string(R"({"entity_id":["media_player.kitchen","media_player.bedroom","media_player.hall"],)") +
            R"("media_content_id":")" + kAnnounceId + R"(","media_content_type":"music","announce":true})");
  rig.answer(0);
  rig.contents = {{"media_player.kitchen", kAnnounceId}, {"media_player.bedroom", "spotify:track:1"},
                  {"media_player.hall", kAnnounceId}};
  rig.scheduler.advance_ms(10'000);
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
  CHECK(rig.connection.posts[1].json_body == R"({"entity_id":["media_player.kitchen","media_player.hall"]})");
}

// GLOSSARY "Stop test" (owner 2026-12-29): STOP TEST stops the test's sound on every speaker, whatever they report.
TEST_CASE("rest_alarm: stop_test stops the test's sound on every speaker and ends its ring") {
  Rig rig;
  HaSettings settings = make_settings(HaRestAlarm::speaker);
  settings.rest_alarm_speakers = {{.entity_id = "media_player.kitchen", .name = "Kitchen"},
                                  {.entity_id = "media_player.bedroom", .name = "Bedroom"}};
  std::vector<bool> ends;
  rig.sender.stop_test();  // nothing rings: nothing sent
  CHECK(rig.connection.posts.empty());
  rig.sender.send_test(settings, make_call(30), {}, [&ends](bool is_stopped) { ends.push_back(is_stopped); });
  CHECK_FALSE(rig.sender.is_test_ringing());  // not answered yet
  rig.answer(0);
  CHECK(rig.sender.is_test_ringing());
  rig.content_id = "spotify:track:1";  // the players keep the music's id: a tap would stop nothing, STOP TEST does
  rig.scheduler.advance_ms(2'000);
  rig.sender.stop_test();
  REQUIRE(rig.connection.posts.size() == 2);
  CHECK(rig.connection.posts[1].path == home_assistant::kMediaStopPath);
  CHECK(rig.connection.posts[1].json_body == R"({"entity_id":["media_player.kitchen","media_player.bedroom"]})");
  CHECK(ends == std::vector<bool>{true});
  CHECK_FALSE(rig.sender.is_test_ringing());
  rig.content_id = kAnnounceId;
  rig.scheduler.advance_ms(60'000);
  CHECK(rig.connection.posts.size() == 2);  // the ring's checks are over: no second stop
  rig.sender.stop_test();
  CHECK(rig.connection.posts.size() == 2);
  CHECK(ends.size() == 1);
  CHECK(rig.log.back() == "rest alarm: test stopped");
}

// Code review 2026-12-29: STOP TEST while Home Assistant is away stops nothing, so it never says Stopped.
TEST_CASE("rest_alarm: stop_test while not connected says why and drops the ring") {
  for (const auto [status, error] : {std::pair{HaStatus::unreachable, shared::Error::network_unreachable},
                                     std::pair{HaStatus::logged_out, shared::Error::auth_rejected}}) {
    Rig rig;
    std::vector<bool> ends;
    rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(30), {},
                         [&ends](bool is_stopped) { ends.push_back(is_stopped); });
    rig.answer(0);
    REQUIRE(rig.sender.is_test_ringing());
    rig.connection.status = status;
    const shared::Result<void> stopped = rig.sender.stop_test();
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error() == error);
    CHECK(ends.empty());  // never "Stopped."
    CHECK_FALSE(rig.sender.is_test_ringing());
    CHECK(rig.count_posts(home_assistant::kMediaStopPath) == 0);
    rig.connection.status = HaStatus::connected;
    rig.scheduler.advance_ms(60'000);
    CHECK(ends.empty());  // the ring's checks are over too
    CHECK(rig.count_posts(home_assistant::kMediaStopPath) == 0);
  }
}

TEST_CASE("rest_alarm: a test's ring ends by itself, by a tap, or for a newer alarm") {
  int64_t touched_at_ms = -1'000'000;
  Rig rig;
  rig.sender.get_touch_idle_ms = [&rig, &touched_at_ms] {
    return static_cast<int64_t>(rig.scheduler.get_now_ms()) - touched_at_ms;
  };
  std::vector<bool> ends;
  const auto heard = [&ends](bool is_stopped) { ends.push_back(is_stopped); };
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(5), {}, heard);
  rig.answer(0);
  rig.scheduler.advance_ms(5'000);
  CHECK(ends == std::vector<bool>{false});  // Alarm stops after
  CHECK_FALSE(rig.sender.is_test_ringing());

  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(30), {}, heard);
  rig.answer(1);
  rig.scheduler.advance_ms(2'000);
  touched_at_ms = static_cast<int64_t>(rig.scheduler.get_now_ms());  // a tap elsewhere on the board
  rig.scheduler.advance_ms(home_assistant::kRingCheckMs);
  CHECK(ends == std::vector<bool>{false, true});

  rig.sender.send_test(make_settings(HaRestAlarm::speaker), make_call(30), {}, heard);
  rig.answer(2);
  rig.scheduler.advance_ms(1'000);
  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-9 1000");  // a real rest alarm now
  CHECK(ends == std::vector<bool>{false, true, false});
  CHECK_FALSE(rig.sender.is_test_ringing());
  rig.answer(3);
  CHECK_FALSE(rig.sender.is_test_ringing());  // the rest alarm's ring is no test
  rig.sender.stop_test();
  CHECK(rig.count_posts(home_assistant::kMediaStopPath) == 0);  // never a rest alarm's sound by STOP TEST
  rig.scheduler.advance_ms(60'000);
  CHECK(ends.size() == 3);

  // Notify: no ring.
  rig.sender.send_test(make_settings(HaRestAlarm::notify), make_call(30), {}, heard);
  rig.answer(4);
  CHECK(ends.size() == 3);
  CHECK_FALSE(rig.sender.is_test_ringing());
}
