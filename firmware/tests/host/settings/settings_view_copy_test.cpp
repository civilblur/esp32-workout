#include <doctest/doctest.h>

#include <string>

#include "history/model/training_settings.h"
#include "settings/ui/settings_view.h"

using settings::Theme;
using settings::ui::make_settings_view;
using settings::ui::RowId;
using settings::ui::RowKind;
using settings::ui::SettingsGroup;
using settings::ui::SettingsInput;
using settings::ui::SettingsRow;
using settings::ui::SettingsView;

namespace {

SettingsInput make_input() {
  return {.settings = history::make_seed_settings(),
          .plate_count = 12,
          .handle_count = 1,
          .wifi_name = "Hemma",
          .theme = Theme::dark,
          .version = "0.0.0",
          .has_failed = false};
}

// A view's row, found in any of the groups (the row ids are unique over all of them).
const SettingsRow& find_row(const SettingsView& view, RowId id) {
  for (const auto& section : view.sections) {
    for (const SettingsRow& row : section.rows) {
      if (row.id == id) return row;
    }
  }
  FAIL("no such row");
  return view.sections.front().rows.front();
}


SettingsView make_group(const SettingsInput& input, RowId id) {
  for (const SettingsGroup group : {SettingsGroup::top, SettingsGroup::reminders, SettingsGroup::rest_alarm,
                                    SettingsGroup::equipment, SettingsGroup::screen, SettingsGroup::media}) {
    SettingsView view = make_settings_view(input, group);
    for (const auto& section : view.sections) {
      for (const SettingsRow& row : section.rows) {
        if (row.id == id) return view;
      }
    }
  }
  FAIL("no group has the row");
  return {};
}

const SettingsRow& get_row(const SettingsView& view, RowId id) { return find_row(view, id); }

}  // namespace

// GLOSSARY "Settings group" (owner 2026-12-29: drill-downs instead of a flat list).
TEST_CASE("settings_view.the_tab_is_a_list_of_groups") {
  SettingsInput input = make_input();
  input.screen = {.brightness = "75 %", .timeout = "10 min"};
  input.ha = {.music_player = "Living room speaker", .rest_alarm = "Speaker"};
  const SettingsView view = make_settings_view(input);
  CHECK(view.title.empty());
  REQUIRE(view.sections.size() == 4);
  CHECK(view.sections[0].label == "Training");
  CHECK(view.sections[1].label == "Device");
  CHECK(view.sections[2].label == "Connections");
  CHECK(view.sections[3].label == "System");
  CHECK(get_row(view, RowId::reminders).value == "2 days a week");
  CHECK(get_row(view, RowId::rest_alarm_group).label == "Rest alarm");
  CHECK(get_row(view, RowId::rest_alarm_group).value == "Rings 10 s · Speaker");
  CHECK(get_row(view, RowId::equipment).value == "12 plates · 1 handle");
  CHECK(get_row(view, RowId::screen).value == "75 % · Off after 10 min");
  CHECK(get_row(view, RowId::media).value == "Living room speaker");
  CHECK(get_row(view, RowId::wifi).value == "Hemma");
  CHECK(get_row(view, RowId::about).value == "V0.0.0");
  for (const auto& section : view.sections) {
    for (const SettingsRow& row : section.rows) CHECK(row.kind == RowKind::link);
  }
  input.settings.weekly_target = 1;
  input.screen.is_always_on = true;
  input.ha.is_rest_alarm_warn = true;
  const SettingsView other = make_settings_view(input);
  CHECK(get_row(other, RowId::reminders).value == "1 day a week");
  CHECK(get_row(other, RowId::screen).value == "75 % · Always on");
  CHECK(get_row(other, RowId::rest_alarm_group).is_value_warn);
  // Home Assistant's part Off: left out ("· Off" read as the whole alarm off; UX review 2026-12-30).
  input.ha = {.rest_alarm = "Off", .is_rest_alarm_off = true};
  CHECK(get_row(make_settings_view(input), RowId::rest_alarm_group).value == "Rings 10 s");
}

TEST_CASE("settings_view.reminders_values_off_and_failed") {
  SettingsInput input = make_input();
  SettingsView view = make_settings_view(input, SettingsGroup::reminders);
  CHECK(view.title == "Reminders");
  REQUIRE(view.sections.size() == 1);
  CHECK(view.sections[0].label.empty());
  CHECK(get_row(view, RowId::weekly_target).value == "2 days");
  CHECK(get_row(view, RowId::remind_after).value == "3 days");
  CHECK(get_row(view, RowId::heads_up).value == "1 day");
  CHECK(view.sections[0].notice.empty());
  input.settings.heads_up_days = 0;
  input.has_failed = true;
  view = make_settings_view(input, SettingsGroup::reminders);
  CHECK(get_row(view, RowId::heads_up).value == "Off");
  CHECK_FALSE(get_row(view, RowId::heads_up).can_less);
  CHECK(view.sections[0].notice == "Not saved. Try again");
  CHECK(make_settings_view(input).sections[0].notice == "Not saved. Try again");  // the tab says so too
}

TEST_CASE("settings_view.a_stored_target_above_the_limit") {
  SettingsInput input = make_input();
  input.settings.weekly_target = 9;
  const SettingsView view = make_settings_view(input, SettingsGroup::reminders);
  const SettingsRow& row = find_row(view, RowId::weekly_target);
  CHECK(row.value == "9 days");
  CHECK_FALSE(row.can_more);
  CHECK(row.can_less);
}

TEST_CASE("settings_view.equipment_and_connections") {
  SettingsInput input = make_input();
  input.handle_count = 2;
  input.wifi_name.clear();
  input.ha_value = "Unreachable";
  input.is_ha_warn = true;
  const SettingsView equipment = make_settings_view(input, SettingsGroup::equipment);
  CHECK(equipment.title == "Equipment");
  CHECK(get_row(equipment, RowId::weight_plates).value == "12 plates");
  CHECK(get_row(equipment, RowId::handles).value == "2 handles");
  const SettingsView view = make_settings_view(input);
  const std::vector<SettingsRow>& rows = view.sections[2].rows;
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].id == RowId::wifi);
  CHECK(rows[0].value == "Not connected");
  CHECK(rows[1].id == RowId::home_assistant);
  CHECK(rows[1].value == "Unreachable");
  CHECK(rows[1].is_value_warn);
  CHECK(rows[2].id == RowId::server);
}

// esp32-music-display's DISPLAY sub-menu, in three sections.
TEST_CASE("settings_view.screen_group") {
  SettingsInput input = make_input();
  input.theme = Theme::light;
  input.screen = {.brightness = "Up to 75 %",
                  .relative_brightness = "Living room lights",
                  .auto_dim = "60 s",
                  .timeout = "30 s",
                  .can_shorten_timeout = false,
                  .can_lengthen_timeout = true,
                  .sleep = "23:00–07:00",
                  .presence_sensor = "Living room presence",
                  .notice = "The screen turns off before it would dim.",
                  .is_auto_dim_warn = true,
                  .rotations = {"0°", "90°", "180°", "270°"},
                  .rotation_index = 2};
  const SettingsView view = make_settings_view(input, SettingsGroup::screen);
  CHECK(view.title == "Screen");
  REQUIRE(view.sections.size() == 3);
  CHECK(view.sections[0].label == "Level");
  CHECK(view.sections[1].label == "Screen off");
  CHECK(view.sections[2].label == "Look");
  const auto& light = view.sections[0].rows;
  REQUIRE(light.size() == 3);
  CHECK(light[0].id == RowId::brightness);
  CHECK(light[0].value == "Up to 75 %");
  CHECK(light[1].id == RowId::relative_brightness);
  CHECK(light[1].label == "Relative brightness");
  CHECK(light[1].value == "Living room lights");
  CHECK(light[2].id == RowId::auto_dim);
  CHECK(light[2].is_value_warn);
  CHECK(view.sections[0].notice == "The screen turns off before it would dim.");
  const auto& off = view.sections[1].rows;
  REQUIRE(off.size() == 3);
  CHECK(off[0].label == "Screen off after");
  CHECK(off[0].kind == RowKind::stepper);
  CHECK_FALSE(off[0].can_less);
  CHECK(off[0].can_more);
  CHECK(off[1].label == "Sleep");
  CHECK(off[2].id == RowId::presence_sensor);
  CHECK(off[2].value == "Living room presence");
  const auto& look = view.sections[2].rows;
  REQUIRE(look.size() == 2);
  CHECK(look[0].id == RowId::theme);
  CHECK(look[0].options == std::vector<std::string>{"Dark", "Light"});
  CHECK(look[0].selected == 1);
  CHECK_FALSE(look[0].is_figures);
  CHECK(look[1].id == RowId::screen_rotation);
  CHECK(look[1].selected == 2);
  CHECK(look[1].is_figures);
  CHECK(get_row(make_settings_view(input), RowId::screen).is_value_warn);
}

TEST_CASE("settings_view.media_group") {
  SettingsInput input = make_input();
  input.ha = {.music_player = "Living room speaker",
              .has_player = true,
              .media_control = "Same as media player",
              .media_volume = "Living room amp",
              .media_volume_level = "Same as volume control",
              .trigger_buttons = "2 buttons"};
  const SettingsView view = make_settings_view(input, SettingsGroup::media);
  CHECK(view.title == "Media");
  REQUIRE(view.sections.size() == 3);
  CHECK(view.sections[0].label == "Player");
  CHECK(view.sections[1].label == "Volume");
  CHECK(view.sections[2].label == "Triggers");
  CHECK(get_row(view, RowId::music_player).label == "Media player");
  CHECK(get_row(view, RowId::media_control).label == "Playback control");
  CHECK(get_row(view, RowId::media_volume).value == "Living room amp");
  CHECK(get_row(view, RowId::media_volume_level).label == "Volume level");
  CHECK(get_row(view, RowId::media_volume_level).value == "Same as volume control");
  CHECK(get_row(view, RowId::trigger_buttons).value == "2 buttons");
  input.ha.has_failed = true;
  input.journal_state = journal::JournalState::read_only;
  CHECK(make_settings_view(input, SettingsGroup::media).sections[1].notice == "Newer log version. Nothing is saved");
  CHECK(make_settings_view(input).sections[1].notice == "Newer log version. Nothing is saved");
  CHECK(make_settings_view(input).sections[0].notice.empty());  // the training settings' line is their own
}

TEST_CASE("settings_view.rest_alarm_group_and_alarm_stops_after_steps_5_10_30") {
  SettingsInput input = make_input();
  input.ha.rest_alarm = "No Notify action";
  input.ha.is_rest_alarm_warn = true;
  const SettingsView view = make_settings_view(input, SettingsGroup::rest_alarm);
  CHECK(view.title == "Rest alarm");
  const SettingsRow& on_ha = get_row(view, RowId::rest_alarm);
  CHECK(on_ha.label == "On Home Assistant");
  CHECK(on_ha.value == "No Notify action");
  CHECK(on_ha.is_value_warn);
  const SettingsRow& row = get_row(view, RowId::rest_alarm_stop);
  CHECK(row.label == "Alarm stops after");
  CHECK(row.kind == RowKind::stepper);
  CHECK(row.value == "10 s");
  const std::vector<std::pair<int32_t, std::string>> values{{5, "5 s"}, {10, "10 s"}, {30, "30 s"}};
  for (const auto& [stop_s, text] : values) {
    CAPTURE(stop_s);
    input.settings.rest_alarm_stop_s = stop_s;
    const SettingsView shown_view = make_group(input, RowId::rest_alarm_stop);
    const SettingsRow& shown = find_row(shown_view, RowId::rest_alarm_stop);
    CHECK(shown.value == text);
    CHECK(shown.can_less == (stop_s != 5));
    CHECK(shown.can_more == (stop_s != 30));
  }
}
