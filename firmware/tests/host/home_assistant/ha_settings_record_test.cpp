#include "home_assistant/model/ha_settings_record.h"

#include <doctest/doctest.h>

#include "record_test_support.h"

using home_assistant::HaSettings;

namespace {

HaSettings parse(std::string_view data) {
  const auto settings = home_assistant::parse_ha_settings(data);
  REQUIRE(settings.has_value());
  return *settings;
}

}  // namespace

TEST_CASE("ha_settings_record.reads_the_fixture") {
  const journal::Record record = test_support::read_fixture("ha_settings");
  CHECK(record.kind == journal::RecordKind::ha_settings);
  const HaSettings settings = parse(record.data);
  REQUIRE(settings.media_player.has_value());
  CHECK(settings.media_player->entity_id == "media_player.living_room");
  CHECK(settings.media_player->name == "Living room");
  REQUIRE(settings.presence_sensor.has_value());
  CHECK(settings.presence_sensor->entity_id == "binary_sensor.gym_presence");
  CHECK_FALSE(settings.reference_light.has_value());
  CHECK(settings.reference_max_pct == 70);
  CHECK(settings.notify_action == "notify.mobile_app_phone");
  CHECK_FALSE(settings.auto_workout_music);
  CHECK(settings.ha_rest_alarm == home_assistant::HaRestAlarm::speaker);
  CHECK_FALSE(settings.media_control.has_value());  // null: the media player
  REQUIRE(settings.media_volume.has_value());
  CHECK(settings.media_volume->entity_id == "media_player.living_room_amp");
  CHECK(settings.media_volume->name == "Living room amp");
  REQUIRE(settings.rest_alarm_speakers.size() == 2);  // the list wins over the single key
  CHECK(settings.rest_alarm_speakers[0].entity_id == "media_player.kitchen");
  CHECK(settings.rest_alarm_speakers[1].entity_id == "media_player.bedroom");
  CHECK(settings.rest_alarm_speakers[1].name == "Bedroom");
  // The voice the Speaker spoke with until 2026-12-28: ignored, kept as it was.
  CHECK(settings.other_keys == R"({"ha_rest_alarm_voice":{"entity_id":"tts.piper","name":"Piper"}})");
}

TEST_CASE("ha_settings_record.round_trip_keeps_unknown_keys") {
  test_support::check_round_trip(
      journal::RecordKind::ha_settings,
      [](const journal::Record& record) { return home_assistant::parse_ha_settings(record.data); },
      home_assistant::encode_ha_settings);
}

TEST_CASE("ha_settings_record.equality_reads_only_an_entitys_id_and_name") {
  HaSettings picked;
  picked.media_player = home_assistant::EntityOption{
      .entity_id = "media_player.a", .name = "A", .state = "playing", .device_class = "speaker", .unit = "%"};
  const HaSettings stored = parse(home_assistant::encode_ha_settings(picked));
  CHECK(stored == picked);
  HaSettings other = stored;
  other.media_player->name = "B";
  CHECK_FALSE(other == stored);
  other = stored;
  other.media_player->entity_id = "media_player.b";
  CHECK_FALSE(other == stored);
  other = stored;
  other.media_player.reset();
  CHECK_FALSE(other == stored);
}

TEST_CASE("ha_settings_record.a_failed_allocation_gives_an_empty_encode") {
  HaSettings settings = parse(test_support::read_fixture("ha_settings").data);
  settings.reference_light = home_assistant::EntityOption{.entity_id = "light.gym", .name = "Gym"};
  REQUIRE((settings.media_player && settings.presence_sensor));
  test_support::check_no_partial_encode([&] { return home_assistant::encode_ha_settings(settings); });
}

TEST_CASE("ha_settings_record.the_seed_is_the_defaults") {
  const auto samples = test_support::read_samples(journal::RecordKind::ha_settings);
  REQUIRE(samples.size() == 2);  // the fixture and the seed
  CHECK(samples[1].id.to_hex() == home_assistant::kHaSettingsId);
  CHECK(parse(samples[1].data) == HaSettings{});
  // The seed has no rest alarm key nor the media entities' (no seed revision for them: absent reads as off and as
  // the media player); the default writes them after the seed's own.
  std::string seed_and_rest_alarm = samples[1].data;
  seed_and_rest_alarm.insert(
      seed_and_rest_alarm.size() - 1,
      R"(,"ha_rest_alarm":"off","media_control":null,"media_volume":null,"media_volume_level":null,)"
      R"("rest_alarm_speaker":null,)"
      R"("rest_alarm_speakers":[])");
  CHECK(home_assistant::encode_ha_settings(HaSettings{}) == seed_and_rest_alarm);
}

TEST_CASE("ha_settings_record.media_entities_default_to_the_media_player") {
  // An older record: no media_control, media_volume or rest_alarm_speaker.
  HaSettings settings = parse(R"({"media_player":{"entity_id":"media_player.lr","name":"Living room"}})");
  CHECK_FALSE(settings.media_control.has_value());
  CHECK_FALSE(settings.media_volume.has_value());
  CHECK(settings.rest_alarm_speakers.empty());
  home_assistant::MediaEntityIds ids = home_assistant::to_media_entity_ids(settings);
  CHECK(ids.player == "media_player.lr");
  CHECK(ids.control == "media_player.lr");
  CHECK(ids.volume == "media_player.lr");
  CHECK(ids.level == "media_player.lr");
  CHECK_FALSE(settings.media_volume_level.has_value());
  CHECK(home_assistant::get_alarm_speaker_ids(settings) == std::vector<std::string>{"media_player.lr"});
  // Each set: its own.
  settings = parse(R"({"media_player":{"entity_id":"media_player.lr","name":"Living room"},)"
                   R"("media_control":{"entity_id":"media_player.group","name":"Group"},)"
                   R"("media_volume":{"entity_id":"media_player.amp","name":"Amp"},)"
                   R"("rest_alarm_speaker":{"entity_id":"media_player.kitchen","name":"Kitchen"}})");
  ids = home_assistant::to_media_entity_ids(settings);
  CHECK(ids.player == "media_player.lr");
  CHECK(ids.control == "media_player.group");
  CHECK(ids.volume == "media_player.amp");
  CHECK(ids.level == "media_player.amp");  // no Volume level: the Volume control's own
  // An older record's single speaker: a list of one.
  CHECK(home_assistant::get_alarm_speaker_ids(settings) == std::vector<std::string>{"media_player.kitchen"});
  // No media player: no music controls; the Alarm speaker still plays.
  settings.media_player.reset();
  CHECK(home_assistant::to_media_entity_ids(settings) == home_assistant::MediaEntityIds{});
  CHECK(home_assistant::get_alarm_speaker_ids(settings) == std::vector<std::string>{"media_player.kitchen"});
  settings.rest_alarm_speakers.clear();
  CHECK(home_assistant::get_alarm_speakers(settings).empty());
  // Written back as null, and read the same.
  settings = parse(R"({"media_player":{"entity_id":"media_player.lr","name":"Living room"}})");
  const std::string written = home_assistant::encode_ha_settings(settings);
  CHECK(written.find(R"("media_control":null)") != std::string::npos);
  CHECK(written.find(R"("media_volume_level":null)") != std::string::npos);
  CHECK(written.find(R"("rest_alarm_speaker":null)") != std::string::npos);
  CHECK(written.find(R"("rest_alarm_speakers":[])") != std::string::npos);
  CHECK(parse(written) == settings);
}

TEST_CASE("ha_settings_record.the_volume_level_is_its_own_then_the_volume_control") {
  HaSettings settings = parse(R"({"media_player":{"entity_id":"media_player.lr","name":"Living room"},)"
                              R"("media_volume_level":{"entity_id":"media_player.receiver","name":"Receiver"}})");
  REQUIRE(settings.media_volume_level.has_value());
  CHECK(settings.media_volume_level->name == "Receiver");
  home_assistant::MediaEntityIds ids = home_assistant::to_media_entity_ids(settings);
  CHECK(ids.volume == "media_player.lr");
  CHECK(ids.level == "media_player.receiver");
  CHECK(parse(home_assistant::encode_ha_settings(settings)) == settings);
  // A refused id counts as not set.
  settings.media_volume_level = home_assistant::EntityOption{.entity_id = "light.x", .name = "X"};
  CHECK(home_assistant::to_media_entity_ids(settings).level == "media_player.lr");
  HaSettings other = settings;
  other.media_volume_level.reset();
  CHECK_FALSE(other == settings);
}

TEST_CASE("ha_settings_record.equality_reads_the_media_entities") {
  HaSettings a;
  HaSettings b;
  b.media_control = home_assistant::EntityOption{.entity_id = "media_player.g", .name = "G"};
  CHECK_FALSE(a == b);
  b = {};
  b.media_volume = home_assistant::EntityOption{.entity_id = "media_player.g", .name = "G"};
  CHECK_FALSE(a == b);
  b = {};
  b.rest_alarm_speakers = {home_assistant::EntityOption{.entity_id = "media_player.g", .name = "G"}};
  CHECK_FALSE(a == b);
  a = b;
  b.rest_alarm_speakers.push_back({.entity_id = "media_player.h", .name = "H"});
  CHECK_FALSE(a == b);  // one more
  a.rest_alarm_speakers.insert(a.rest_alarm_speakers.begin(), {.entity_id = "media_player.h", .name = "H"});
  CHECK_FALSE(a == b);  // the same two, another order
}

// Several Alarm speakers (owner 2026-12-29): the list wins over an older record's single key; what can't be a
// speaker, an id again and those past kMaxAlarmSpeakers are left out; written as the list and its first as the single.
TEST_CASE("ha_settings_record.several_alarm_speakers") {
  HaSettings settings = parse(R"({"rest_alarm_speaker":{"entity_id":"media_player.old","name":"Old"},)"
                              R"("rest_alarm_speakers":[{"entity_id":"media_player.a","name":"A"},{"name":"No id"},7,)"
                              R"({"entity_id":"media_player.a","name":"A again"},{"entity_id":"media_player.b","name":"B"}]})");
  REQUIRE(settings.rest_alarm_speakers.size() == 2);
  CHECK(settings.rest_alarm_speakers[0].name == "A");
  CHECK(settings.rest_alarm_speakers[1].entity_id == "media_player.b");
  CHECK(settings.other_keys == "{}");  // both keys are the record's own
  const std::string written = home_assistant::encode_ha_settings(settings);
  CHECK(written.find(R"("rest_alarm_speaker":{"entity_id":"media_player.a","name":"A"})") != std::string::npos);
  CHECK(written.find(R"("rest_alarm_speakers":[{"entity_id":"media_player.a","name":"A"},)"
                     R"({"entity_id":"media_player.b","name":"B"}])") != std::string::npos);
  CHECK(parse(written) == settings);
  // An empty list is none chosen, whatever the single key says.
  settings = parse(R"({"rest_alarm_speaker":{"entity_id":"media_player.old","name":"Old"},"rest_alarm_speakers":[]})");
  CHECK(settings.rest_alarm_speakers.empty());
  // Not a list: the single key.
  settings = parse(R"({"rest_alarm_speaker":{"entity_id":"media_player.old","name":"Old"},"rest_alarm_speakers":"x"})");
  REQUIRE(settings.rest_alarm_speakers.size() == 1);
  CHECK(settings.rest_alarm_speakers[0].entity_id == "media_player.old");
  // At most kMaxAlarmSpeakers.
  std::string many = R"({"rest_alarm_speakers":[)";
  for (int index = 0; index < 10; ++index) {
    many += (index > 0 ? "," : "") + std::string(R"({"entity_id":"media_player.s)") + std::to_string(index) +
            R"(","name":"S"})";
  }
  many += "]}";
  CHECK(parse(many).rest_alarm_speakers.size() == home_assistant::kMaxAlarmSpeakers);
}

TEST_CASE("ha_settings_record.rest_alarm_reads_off_unless_notify_or_speaker") {
  CHECK(parse(R"({"ha_rest_alarm":"notify"})").ha_rest_alarm == home_assistant::HaRestAlarm::notify);
  CHECK(parse(R"({"ha_rest_alarm":"speaker"})").ha_rest_alarm == home_assistant::HaRestAlarm::speaker);
  for (const char* data : {R"({"ha_rest_alarm":"off"})", R"({"ha_rest_alarm":"Speaker"})", R"({"ha_rest_alarm":1})",
                           R"({"ha_rest_alarm":null})", "{}"}) {
    CAPTURE(data);
    CHECK(parse(data).ha_rest_alarm == home_assistant::HaRestAlarm::off);
  }
  for (const auto alarm :
       {home_assistant::HaRestAlarm::off, home_assistant::HaRestAlarm::notify, home_assistant::HaRestAlarm::speaker}) {
    HaSettings settings;
    settings.ha_rest_alarm = alarm;
    CHECK(parse(home_assistant::encode_ha_settings(settings)) == settings);
  }
}

TEST_CASE("ha_settings_record.reference_max_outside_1_to_100_reads_70") {
  CHECK(parse(R"({"reference_max_pct":1})").reference_max_pct == 1);
  CHECK(parse(R"({"reference_max_pct":100})").reference_max_pct == 100);
  for (const char* data : {R"({"reference_max_pct":0})", R"({"reference_max_pct":101})",
                           R"({"reference_max_pct":-5})", R"({"reference_max_pct":"50"})", "{}"}) {
    CAPTURE(data);
    CHECK(parse(data).reference_max_pct == 70);
  }
}

TEST_CASE("ha_settings_record.an_entity_without_an_id_is_none") {
  const HaSettings settings =
      parse(R"({"media_player":{"name":"x"},"presence_sensor":{"entity_id":""},"reference_light":"light.a",)"
            R"("notify_action":""})");
  CHECK(settings == HaSettings{});
}

TEST_CASE("ha_settings_record.refuses_what_is_not_an_object") {
  CHECK_FALSE(home_assistant::parse_ha_settings("[]").has_value());
  CHECK_FALSE(home_assistant::parse_ha_settings("nonsense").has_value());
}

TEST_CASE("ha_settings_record.read_ha_settings_takes_the_stored_record") {
  const journal::Record record = test_support::read_fixture("ha_settings");
  const HaSettings settings = home_assistant::read_ha_settings(record);
  REQUIRE(settings.media_player.has_value());
  CHECK(settings.media_player->entity_id == "media_player.living_room");
  CHECK(home_assistant::read_ha_settings(std::nullopt) == HaSettings{});
  journal::Record hidden = record;
  hidden.is_hidden = true;
  CHECK(home_assistant::read_ha_settings(hidden) == HaSettings{});
  CHECK(home_assistant::read_ha_settings(test_support::with_data(record, "[]")) == HaSettings{});
}

// Review minor 8: a later web's choice survives this device's write of another field.
TEST_CASE("ha_settings_record.an_unknown_rest_alarm_is_written_back_as_it_was") {
  HaSettings settings = parse(R"({"ha_rest_alarm":"both","notify_action":"notify.notify"})");
  CHECK(settings.ha_rest_alarm == home_assistant::HaRestAlarm::off);  // reads off
  settings.notify_action = "notify.mobile_app_phone";
  const std::string written = home_assistant::encode_ha_settings(settings);
  CHECK(written.find(R"("ha_rest_alarm":"both")") != std::string::npos);
  settings.ha_rest_alarm = home_assistant::HaRestAlarm::notify;  // this device's own choice
  settings.unknown_ha_rest_alarm.reset();
  CHECK(home_assistant::encode_ha_settings(settings).find(R"("ha_rest_alarm":"notify")") != std::string::npos);
}
