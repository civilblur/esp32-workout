#include "settings/model/settings_rules.h"

#include <doctest/doctest.h>

#include <string>

#include "fakes/memory_kv_store.h"
#include "history/model/training_settings.h"
#include "journal/model/seed_records.h"

using history::TrainingSettings;
using settings::SettingKey;
using settings::step_setting;
using settings::Theme;

namespace {

TrainingSettings with_values(int32_t target, int32_t remind, int32_t heads_up) {
  TrainingSettings values = history::make_seed_settings();
  values.weekly_target = target;
  values.remind_after_days = remind;
  values.heads_up_days = heads_up;
  return values;
}

}  // namespace

TEST_CASE("settings_rules.limits") {
  CHECK(settings::get_weekly_target_limits().min == 1);
  CHECK(settings::get_weekly_target_limits().max == 7);
  CHECK(settings::get_remind_after_limits().min == 2);
  CHECK(settings::get_remind_after_limits().max == 14);
  CHECK(settings::get_heads_up_limits(3).min == 0);
  CHECK(settings::get_heads_up_limits(3).max == 2);
}

TEST_CASE("settings_rules.steps_stop_at_the_limits") {
  CHECK(step_setting(with_values(7, 3, 1), SettingKey::weekly_target, 1).weekly_target == 7);
  CHECK(step_setting(with_values(1, 3, 1), SettingKey::weekly_target, -1).weekly_target == 1);
  CHECK(step_setting(with_values(2, 14, 1), SettingKey::remind_after, 1).remind_after_days == 14);
  CHECK(step_setting(with_values(2, 2, 1), SettingKey::remind_after, -1).remind_after_days == 2);
  CHECK(step_setting(with_values(2, 3, 2), SettingKey::heads_up, 1).heads_up_days == 2);
  CHECK(step_setting(with_values(2, 3, 0), SettingKey::heads_up, -1).heads_up_days == 0);
  CHECK(step_setting(with_values(2, 3, 1), SettingKey::heads_up, 1).heads_up_days == 2);
}

TEST_CASE("settings_rules.lowering_remind_after_lowers_heads_up") {
  const TrainingSettings lowered = step_setting(with_values(2, 3, 2), SettingKey::remind_after, -1);
  CHECK(lowered.remind_after_days == 2);
  CHECK(lowered.heads_up_days == 1);
}

TEST_CASE("settings_rules.a_stored_value_outside_its_limits_moves_toward_the_range") {
  CHECK(step_setting(with_values(9, 3, 1), SettingKey::weekly_target, 1).weekly_target == 9);
  CHECK(step_setting(with_values(9, 3, 1), SettingKey::weekly_target, -1).weekly_target == 8);
  CHECK(step_setting(with_values(2, 1, 0), SettingKey::remind_after, -1).remind_after_days == 1);
  CHECK(step_setting(with_values(2, 1, 0), SettingKey::remind_after, 1).remind_after_days == 2);
}

TEST_CASE("settings_rules.alarm_stops_after_steps_5_10_30_never") {
  TrainingSettings values = history::make_seed_settings();
  REQUIRE(values.rest_alarm_stop_s == 10);
  values = step_setting(values, SettingKey::rest_alarm_stop, 1);
  CHECK(values.rest_alarm_stop_s == 30);
  values = step_setting(values, SettingKey::rest_alarm_stop, 1);
  CHECK(values.rest_alarm_stop_s == 0);  // Never, at the + end
  values = step_setting(values, SettingKey::rest_alarm_stop, 1);
  CHECK(values.rest_alarm_stop_s == 0);
  for (const int32_t expected : {30, 10, 5, 5}) {
    values = step_setting(values, SettingKey::rest_alarm_stop, -1);
    CHECK(values.rest_alarm_stop_s == expected);
  }
  values.rest_alarm_stop_s = 15;  // not a value: stepped from 10 s's place
  CHECK(step_setting(values, SettingKey::rest_alarm_stop, 1).rest_alarm_stop_s == 30);
  values.rest_alarm_stop_s = 10;  // a later web's 60, read as 10: a step makes it this device's
  values.unknown_rest_alarm_stop_s = 60;
  const TrainingSettings stepped = step_setting(values, SettingKey::rest_alarm_stop, -1);
  CHECK(stepped.rest_alarm_stop_s == 5);
  CHECK_FALSE(stepped.unknown_rest_alarm_stop_s.has_value());
  CHECK(settings::get_rest_alarm_stop_index(0) == 3);
}

TEST_CASE("settings_rules.write_uses_the_settings_id") {
  TrainingSettings values = history::make_seed_settings();
  values.other_keys = R"({"later":1})";
  const journal::Record record = settings::to_settings_record(values, {1'700'000'000'000, true});
  const auto seeds = journal::get_seed_records();
  journal::RecordId seed_id;
  for (const journal::Record& seed : seeds) {
    if (seed.kind == journal::RecordKind::settings) seed_id = seed.id;
  }
  CHECK(record.id == seed_id);
  CHECK(record.kind == journal::RecordKind::settings);
  CHECK(record.changed_at_ms == 1'700'000'000'000);
  CHECK(record.is_approx);
  CHECK_FALSE(record.is_hidden);
  const auto decoded = history::decode_settings(record);
  REQUIRE(decoded.has_value());
  CHECK(*decoded == values);
}

TEST_CASE("settings_rules.theme_is_dark_until_written") {
  MemoryKvStore store;
  CHECK(settings::read_theme(store) == Theme::dark);
  REQUIRE(settings::write_theme(store, Theme::light).has_value());
  CHECK(store.read_string("theme").value_or("") == "light");
  CHECK(settings::read_theme(store) == Theme::light);
  REQUIRE(settings::write_theme(store, Theme::dark).has_value());
  CHECK(store.read_string("theme").value_or("") == "dark");
  CHECK(settings::read_theme(store) == Theme::dark);
  REQUIRE(store.write_string("theme", "purple").has_value());
  CHECK(settings::read_theme(store) == Theme::dark);
}
