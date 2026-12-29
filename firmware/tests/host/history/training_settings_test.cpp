#include "history/model/training_settings.h"

#include <doctest/doctest.h>

#include <utility>
#include <vector>

#include "record_test_support.h"

using test_support::read_fixture;
using test_support::with_data;

TEST_CASE("training_settings.round_trips_fixture_and_seed") {
  test_support::check_round_trip(journal::RecordKind::settings, history::decode_settings, history::encode_settings_data);
}

TEST_CASE("training_settings.seed_and_defaults") {
  const auto seed = history::make_seed_settings();
  CHECK(seed.weekly_target == 2);
  CHECK(seed.remind_after_days == 3);
  CHECK(seed.heads_up_days == 1);
  CHECK(seed.session_gap_min == 120);
  CHECK(seed.rest_alarm_stop_s == 10);
  CHECK(history::encode_settings_data(seed) ==
        R"({"weekly_target":2,"remind_after_days":3,"heads_up_days":1,"session_gap_min":120,"rest_alarm_stop_s":10})");
}

TEST_CASE("training_settings.rest_alarm_stop_s_round_trips") {
  const journal::Record record = read_fixture("settings-rest_alarm_stop");
  const auto settings = history::decode_settings(record);
  REQUIRE(settings.has_value());
  CHECK(settings->rest_alarm_stop_s == 30);
  CHECK(settings->other_keys == R"({"rest_alarm":"bell"})");  // the web's sound, kept
  CHECK(history::get_rest_alarm(*settings) == "bell");
  for (const int32_t stop_s : history::kRestAlarmStopValues) {
    CAPTURE(stop_s);
    history::TrainingSettings values = *settings;
    values.rest_alarm_stop_s = stop_s;
    const auto again = history::decode_settings(with_data(record, history::encode_settings_data(values)));
    REQUIRE(again.has_value());
    CHECK(again->rest_alarm_stop_s == stop_s);
    CHECK(again->other_keys == R"({"rest_alarm":"bell"})");
  }
}

TEST_CASE("training_settings.rest_alarm_reads_as_stored") {
  for (const auto& [data, want] : std::vector<std::pair<const char*, const char*>>{
           {R"({"weekly_target":2,"rest_alarm":"triple_beep"})", "triple_beep"},
           {R"({"weekly_target":2,"rest_alarm":"off"})", "off"},
           {R"({"weekly_target":2,"rest_alarm":"gong"})", "gong"},
           {R"({"weekly_target":2,"rest_alarm":3})", ""},
           {R"({"weekly_target":2})", ""}}) {
    CAPTURE(data);
    const auto settings = history::decode_settings(with_data(read_fixture("settings"), data));
    REQUIRE(settings.has_value());
    CHECK(history::get_rest_alarm(*settings) == want);
  }
  CHECK(history::get_rest_alarm(history::TrainingSettings{}).empty());
}

TEST_CASE("training_settings.an_unknown_rest_alarm_stop_reads_10") {
  for (const char* data : {R"({"weekly_target":2,"rest_alarm_stop_s":15})", R"({"weekly_target":2,"rest_alarm_stop_s":-1})",
                           R"({"weekly_target":2,"rest_alarm_stop_s":"30"})", R"({"weekly_target":2})"}) {
    CAPTURE(data);
    const auto settings = history::decode_settings(with_data(read_fixture("settings"), data));
    REQUIRE(settings.has_value());
    CHECK(settings->rest_alarm_stop_s == 10);
  }
  // The old Never (owner 2026-12-28: "the never should not be an option"): unknown, reads 10, written back as it was.
  const auto never = history::decode_settings(
      with_data(read_fixture("settings"), R"({"weekly_target":2,"rest_alarm_stop_s":0})"));
  REQUIRE(never.has_value());
  CHECK(never->rest_alarm_stop_s == 10);
  CHECK(never->unknown_rest_alarm_stop_s == 0);
}

TEST_CASE("training_settings.weekly_target_is_required") {
  for (const char* data : {"{}", R"({"weekly_target":"2"})"}) {
    const auto settings = history::decode_settings(with_data(read_fixture("settings"), data));
    REQUIRE_FALSE(settings.has_value());
    CHECK(settings.error() == shared::Error::protocol_invalid);
  }
}

TEST_CASE("training_settings.weekly_target_of_zero_or_less_is_two") {
  for (const char* data : {R"({"weekly_target":0})", R"({"weekly_target":-1})"}) {
    const auto settings = history::decode_settings(with_data(read_fixture("settings"), data));
    REQUIRE(settings.has_value());
    CHECK(settings->weekly_target == 2);
  }
}

TEST_CASE("training_settings.the_id_is_the_records") {
  journal::Record record = read_fixture("settings");
  record.id = journal::RecordId::parse_hex("0123456789abcdef0123456789abcdef").value();
  const auto settings = history::decode_settings(record);
  REQUIRE(settings.has_value());
  CHECK(settings->id == record.id);
}

// Review minor 8: a later web's value survives this device's write of another field.
TEST_CASE("training_settings.an_unknown_rest_alarm_stop_is_written_back_as_it_was") {
  auto settings =
      history::decode_settings(with_data(read_fixture("settings"), R"({"weekly_target":2,"rest_alarm_stop_s":60})"));
  REQUIRE(settings.has_value());
  CHECK(settings->rest_alarm_stop_s == 10);
  settings->weekly_target = 3;
  CHECK(history::encode_settings_data(*settings).find(R"("rest_alarm_stop_s":60)") != std::string::npos);
}
