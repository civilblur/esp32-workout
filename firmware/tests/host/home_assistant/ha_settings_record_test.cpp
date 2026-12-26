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
}

TEST_CASE("ha_settings_record.round_trip_keeps_unknown_keys") {
  test_support::check_round_trip(
      journal::RecordKind::ha_settings,
      [](const journal::Record& record) { return home_assistant::parse_ha_settings(record.data); },
      home_assistant::encode_ha_settings);
}

TEST_CASE("ha_settings_record.the_seed_is_the_defaults") {
  const auto samples = test_support::read_samples(journal::RecordKind::ha_settings);
  REQUIRE(samples.size() == 2);  // the fixture and the seed
  CHECK(samples[1].id.to_hex() == home_assistant::kHaSettingsId);
  CHECK(parse(samples[1].data) == HaSettings{});
  CHECK(home_assistant::encode_ha_settings(HaSettings{}) == samples[1].data);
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
