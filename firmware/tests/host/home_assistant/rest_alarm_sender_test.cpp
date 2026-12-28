// home_assistant::RestAlarmSender and the rest alarm's rules (home_assistant/service/rest_alarm_sender.h,
// model/rest_alarm.h; task 6c-6b, rulings R50, R53): rest end → one notify or one play_media; cancelled, HA down, no
// target → none and nothing later; a send not answered in 10 s is dropped; the Speaker's media_stop follows Alarm
// stops after and only stops the announcement; the notify path is redacted in the log.
#include "home_assistant/service/rest_alarm_sender.h"

#include <doctest/doctest.h>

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
constexpr const char* kAnnounceId = "media-source://tts/tts.piper?message=Rest%20over.%20Shoulder%20press%2C%20set%202.";

HaSettings make_settings(HaRestAlarm alarm) {
  HaSettings settings;
  settings.ha_rest_alarm = alarm;
  settings.notify_action = "notify.mobile_app_phone";
  settings.media_player = home_assistant::EntityOption{.entity_id = "media_player.living_room", .name = "Living room"};
  settings.ha_rest_alarm_voice = home_assistant::EntityOption{.entity_id = "tts.piper", .name = "Piper"};
  return settings;
}

struct Rig {
  FakeHaConnection connection;
  FakeScheduler scheduler;
  home_assistant::RestAlarmSender sender{connection, scheduler};
  std::string content_id;  // the player's, as HaMediaSource reports it
  std::vector<std::string> log;

  Rig() {
    connection.status = HaStatus::connected;
    sender.get_player_content_id = [this] { return content_id; };
    sender.log = [this](std::string_view line) { log.emplace_back(line); };
  }

  void rest_over(const HaSettings& settings, std::string_view key = "set-1 1000", int64_t late_ms = 0,
                 int32_t stop_s = 10) {
    sender.on_rest_over(key, late_ms, settings, kMessage, stop_s);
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
  HaSettings settings = make_settings(HaRestAlarm::off);
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::none);
  settings.ha_rest_alarm = HaRestAlarm::notify;
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::none);
  settings.notify_action.reset();
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::notify_action);
  settings = make_settings(HaRestAlarm::speaker);
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::none);
  settings.ha_rest_alarm_voice.reset();
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::voice);
  settings.media_player.reset();  // both missing: the Media player first
  CHECK(home_assistant::get_rest_alarm_missing(settings) == RestAlarmMissing::media_player);
}

TEST_CASE("rest_alarm: the announcement's media id and bodies") {
  CHECK(home_assistant::encode_tts_media_id("tts.piper", kMessage) == kAnnounceId);
  CHECK(home_assistant::encode_tts_media_id("tts.piper", "Å & ?") ==
        "media-source://tts/tts.piper?message=%C3%85%20%26%20%3F");
  CHECK(home_assistant::encode_announce_body("media_player.living_room", "media-source://tts/tts.piper?message=x") ==
        R"({"entity_id":"media_player.living_room","media_content_id":"media-source://tts/tts.piper?message=x",)"
        R"("media_content_type":"music","announce":true})");
  CHECK(home_assistant::encode_entity_body("media_player.living_room") == R"({"entity_id":"media_player.living_room"})");
  CHECK(home_assistant::is_announcement_id(kAnnounceId));
  CHECK(home_assistant::is_announcement_id("http://192.168.1.20:8123/api/tts_proxy/abc123_en_-_tts.piper.mp3"));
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

TEST_CASE("rest_alarm: rest end sends one tts announcement on the Media player") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::speaker));
  REQUIRE(rig.connection.posts.size() == 1);
  CHECK(rig.connection.posts[0].path == home_assistant::kPlayMediaPath);
  CHECK(rig.connection.posts[0].json_body ==
        std::string(R"({"entity_id":"media_player.living_room","media_content_id":")") + kAnnounceId +
            R"(","media_content_type":"music","announce":true})");
  CHECK(rig.connection.posts[0].log_path.empty());  // the path holds nothing personal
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
  HaSettings no_voice = make_settings(HaRestAlarm::speaker);
  no_voice.ha_rest_alarm_voice.reset();
  rig.rest_over(no_voice, "c");
  HaSettings no_player = make_settings(HaRestAlarm::speaker);
  no_player.media_player.reset();
  rig.rest_over(no_player, "d");
  CHECK(rig.connection.posts.empty());
}

TEST_CASE("rest_alarm: a send not answered within 10 s is dropped") {
  Rig rig;
  std::vector<shared::Result<void>> results;
  rig.sender.send_test(make_settings(HaRestAlarm::speaker), kMessage, 10,
                       [&results](shared::Result<void> result) { results.push_back(result); });
  REQUIRE(rig.connection.posts.size() == 1);
  rig.scheduler.advance_ms(home_assistant::kRestAlarmAnswerMs - 1);
  CHECK(results.empty());
  rig.scheduler.advance_ms(1);
  REQUIRE(results.size() == 1);
  CHECK(results[0].error() == shared::Error::timed_out);
  rig.content_id = kAnnounceId;
  rig.answer(0);  // the late answer: dropped, no stop follows
  rig.scheduler.advance_ms(60'000);
  CHECK(results.size() == 1);
  CHECK(rig.connection.posts.size() == 1);
  CHECK(rig.log == std::vector<std::string>{"rest alarm: dropped, no answer in 10 s"});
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

TEST_CASE("rest_alarm: never sends no media_stop") {
  Rig rig;
  rig.rest_over(make_settings(HaRestAlarm::speaker), "set-1 1000", 0, 0);
  rig.answer(0);
  rig.content_id = kAnnounceId;
  rig.scheduler.advance_ms(10 * 60'000);
  CHECK(rig.connection.posts.size() == 1);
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
  rig.content_id = "http://192.168.1.20:8123/api/tts_proxy/abc_en_-_tts.piper.mp3";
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
  rig.sender.send_test(make_settings(HaRestAlarm::notify), kMessage, 10, record);
  rig.answer(0);
  rig.sender.send_test(make_settings(HaRestAlarm::notify), kMessage, 10, record);
  rig.answer(1, std::unexpected(shared::Error::remote_rejected));
  rig.sender.send_test(make_settings(HaRestAlarm::off), kMessage, 10, record);
  rig.connection.status = HaStatus::logged_out;
  rig.sender.send_test(make_settings(HaRestAlarm::notify), kMessage, 10, record);
  rig.connection.status = HaStatus::unreachable;
  rig.sender.send_test(make_settings(HaRestAlarm::notify), kMessage, 10, record);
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
    CHECK(line.find("piper") == std::string::npos);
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
    sender.send_test(make_settings(HaRestAlarm::speaker), kMessage, 5, [&done_count](shared::Result<void>) {
      ++done_count;
    });
  }
  REQUIRE(connection.posts.size() == 1);
  connection.posts[0].on_done(std::vector<uint8_t>{});
  scheduler.advance_ms(60'000);
  CHECK(done_count == 0);
}
