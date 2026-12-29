#include <doctest/doctest.h>

#include <string>

#include "history/model/training_settings.h"
#include "settings/ui/settings_view.h"

using settings::Theme;
using settings::ui::make_settings_view;
using settings::ui::RowId;
using settings::ui::RowKind;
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

const SettingsRow& find_row(const SettingsView& view, RowId id) {
  for (const auto& section : view.sections) {
    for (const SettingsRow& row : section.rows) {
      if (row.id == id) return row;
    }
  }
  FAIL("no such row");
  return view.sections.front().rows.front();
}

}  // namespace

TEST_CASE("settings_view.sections_and_values") {
  const SettingsView view = make_settings_view(make_input());
  REQUIRE(view.sections.size() == 6);
  CHECK(view.sections[0].label == "Training");
  CHECK(view.sections[1].label == "Equipment");
  CHECK(view.sections[2].label == "Screen");
  CHECK(view.sections[3].label == "Home Assistant");
  CHECK(view.sections[4].label == "Connections");
  CHECK(view.sections[5].label == "System");
  CHECK(find_row(view, RowId::weekly_target).value == "2 days");
  CHECK(find_row(view, RowId::remind_after).value == "3 days");
  CHECK(find_row(view, RowId::heads_up).value == "1 day");
  CHECK(find_row(view, RowId::weight_plates).value == "12 plates");
  CHECK(find_row(view, RowId::handles).value == "1 handle");
  CHECK(find_row(view, RowId::wifi).value == "Hemma");
  CHECK(find_row(view, RowId::about).value == "V0.0.0");
  CHECK(find_row(view, RowId::theme).kind == RowKind::segmented);
  CHECK(find_row(view, RowId::theme).options == std::vector<std::string>{"Dark", "Light"});
  CHECK(find_row(view, RowId::theme).selected == 0);
  CHECK(view.sections[0].notice.empty());
}

TEST_CASE("settings_view.off_not_connected_light_and_failed") {
  SettingsInput input = make_input();
  input.settings.heads_up_days = 0;
  input.handle_count = 2;
  input.wifi_name.clear();
  input.theme = Theme::light;
  input.has_failed = true;
  const SettingsView view = make_settings_view(input);
  CHECK(find_row(view, RowId::heads_up).value == "Off");
  CHECK_FALSE(find_row(view, RowId::heads_up).can_less);
  CHECK(find_row(view, RowId::handles).value == "2 handles");
  CHECK(find_row(view, RowId::wifi).value == "Not connected");
  CHECK(find_row(view, RowId::theme).selected == 1);
  CHECK(view.sections[0].notice == "Not saved. Try again");
}

TEST_CASE("settings_view.a_stored_target_above_the_limit") {
  SettingsInput input = make_input();
  input.settings.weekly_target = 9;
  const SettingsView view = make_settings_view(input);
  const SettingsRow& row = find_row(view, RowId::weekly_target);
  CHECK(row.value == "9 days");
  CHECK_FALSE(row.can_more);
  CHECK(row.can_less);
}

TEST_CASE("settings_view.home_assistant_row_between_wifi_and_server") {
  SettingsInput input = make_input();
  input.ha_value = "Unreachable";
  input.is_ha_warn = true;
  const SettingsView view = make_settings_view(input);
  const std::vector<SettingsRow>& rows = view.sections[4].rows;
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].id == RowId::wifi);
  CHECK(rows[1].id == RowId::home_assistant);
  CHECK(rows[1].label == "Home Assistant");
  CHECK(rows[1].kind == RowKind::link);
  CHECK(rows[1].value == "Unreachable");
  CHECK(rows[1].is_value_warn);
  CHECK(rows[2].id == RowId::server);
  CHECK_FALSE(rows[2].is_value_warn);
}

TEST_CASE("settings_view.screen_rows") {
  SettingsInput input = make_input();
  input.screen = {.brightness = "75 %",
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
  const SettingsView view = make_settings_view(input);
  const auto& rows = view.sections[2].rows;
  REQUIRE(rows.size() == 7);
  CHECK(rows[0].label == "Brightness");
  CHECK(rows[0].kind == RowKind::link);
  CHECK(rows[0].value == "75 %");
  CHECK(rows[1].label == "Auto-dim");
  CHECK(rows[1].value == "60 s");
  CHECK(rows[1].is_value_warn);
  CHECK_FALSE(rows[0].is_value_warn);
  CHECK(rows[2].label == "Screen off after");
  CHECK(rows[2].kind == RowKind::stepper);
  CHECK(rows[2].value == "30 s");
  CHECK_FALSE(rows[2].can_less);
  CHECK(rows[2].can_more);
  CHECK(rows[3].label == "Sleep");
  CHECK(rows[3].value == "23:00–07:00");
  CHECK(rows[4].id == RowId::presence_sensor);
  CHECK(rows[4].label == "Presence sensor");
  CHECK(rows[4].kind == RowKind::link);
  CHECK(rows[4].value == "Living room presence");
  CHECK(rows[5].id == RowId::theme);
  CHECK_FALSE(rows[5].is_figures);
  CHECK(rows[6].id == RowId::screen_rotation);
  CHECK(rows[6].label == "Screen rotation");
  CHECK(rows[6].kind == RowKind::segmented);
  CHECK(rows[6].options == std::vector<std::string>{"0°", "90°", "180°", "270°"});
  CHECK(rows[6].selected == 2);
  CHECK(rows[6].is_figures);
  CHECK(view.sections[2].notice == "The screen turns off before it would dim.");
}

TEST_CASE("settings_view.home_assistant_section_notify_music_player_trigger_buttons") {
  SettingsInput input = make_input();
  input.ha = {.notify = "Phone",
              .music_player = "Living room speaker",
              .media_control = "Same as media player",
              .media_volume = "Living room amp",
              .trigger_buttons = "2 buttons",
              .rest_alarm = "Speaker"};
  const SettingsView view = make_settings_view(input);
  const std::vector<SettingsRow>& rows = view.sections[3].rows;
  REQUIRE(rows.size() == 6);
  CHECK(rows[0].id == RowId::notify);
  CHECK(rows[0].label == "Notify action");
  CHECK(rows[0].value == "Phone");
  CHECK(rows[1].id == RowId::music_player);
  CHECK(rows[1].label == "Media player");
  CHECK(rows[1].value == "Living room speaker");
  CHECK(rows[2].id == RowId::media_control);
  CHECK(rows[2].label == "Playback control");
  CHECK(rows[2].value == "Same as media player");
  CHECK(rows[3].id == RowId::media_volume);
  CHECK(rows[3].label == "Volume control");
  CHECK(rows[3].value == "Living room amp");
  CHECK(rows[4].id == RowId::trigger_buttons);
  CHECK(rows[4].label == "Trigger buttons");
  CHECK(rows[4].value == "2 buttons");
  CHECK(rows[5].id == RowId::rest_alarm);
  CHECK(rows[5].label == "Rest alarm on Home Assistant");
  CHECK(rows[5].value == "Speaker");
  CHECK_FALSE(rows[5].is_value_warn);
  for (const SettingsRow& row : rows) CHECK(row.kind == RowKind::link);
  input.ha.rest_alarm = "No voice";
  input.ha.is_rest_alarm_warn = true;
  CHECK(make_settings_view(input).sections[3].rows[5].is_value_warn);
}

TEST_CASE("settings_view.alarm_stops_after_steps_to_never") {
  SettingsInput input = make_input();
  const SettingsView view = make_settings_view(input);
  REQUIRE(view.sections[0].rows.size() == 4);
  const SettingsRow& row = view.sections[0].rows[3];
  CHECK(row.id == RowId::rest_alarm_stop);
  CHECK(row.label == "Alarm stops after");
  CHECK(row.kind == RowKind::stepper);
  CHECK(row.value == "10 s");
  CHECK(row.can_less);
  CHECK(row.can_more);
  const std::vector<std::pair<int32_t, std::string>> values{{5, "5 s"}, {10, "10 s"}, {30, "30 s"}, {0, "Never"}};
  for (const auto& [stop_s, text] : values) {
    CAPTURE(stop_s);
    input.settings.rest_alarm_stop_s = stop_s;
    const SettingsView shown_view = make_settings_view(input);
    const SettingsRow& shown = find_row(shown_view, RowId::rest_alarm_stop);
    CHECK(shown.value == text);
    CHECK(shown.can_less == (stop_s != 5));
    CHECK(shown.can_more == (stop_s != 0));
  }
}

TEST_CASE("settings_view.home_assistant_pick_not_saved") {
  SettingsInput input = make_input();
  input.ha = {.notify = "None", .music_player = "None", .trigger_buttons = "None yet", .has_failed = true};
  input.journal_state = journal::JournalState::read_only;
  const SettingsView view = make_settings_view(input);
  CHECK(view.sections[3].notice == "Newer log version. Nothing is saved");
  CHECK(view.sections[0].notice.empty());  // the training settings' line is their own
  input.ha.has_failed = false;
  CHECK(make_settings_view(input).sections[3].notice.empty());
}
