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
  REQUIRE(settings.ha_rest_alarm_voice.has_value());
  CHECK(settings.ha_rest_alarm_voice->entity_id == "tts.piper");
  CHECK(settings.ha_rest_alarm_voice->name == "Piper");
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
  // The seed has no rest alarm keys (no seed revision for them: absent reads as off and none); the defaults write
  // them after the seed's own.
  std::string seed_and_rest_alarm = samples[1].data;
  seed_and_rest_alarm.insert(seed_and_rest_alarm.size() - 1, R"(,"ha_rest_alarm":"off","ha_rest_alarm_voice":null)");
  CHECK(home_assistant::encode_ha_settings(HaSettings{}) == seed_and_rest_alarm);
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
    settings.ha_rest_alarm_voice = home_assistant::EntityOption{.entity_id = "tts.piper", .name = "Piper"};
    CHECK(parse(home_assistant::encode_ha_settings(settings)) == settings);
  }
  CHECK_FALSE(parse(R"({"ha_rest_alarm_voice":{"name":"x"}})").ha_rest_alarm_voice.has_value());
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
