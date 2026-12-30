#include <array>
#include <string_view>

#include "copy/copy.h"
#include "settings/ui/settings_view.h"

namespace settings::ui {
namespace {

using copy::CopyId;

std::string get_text(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

std::string format_text(CopyId id, const std::string& value) {
  const std::array<std::string_view, 1> values{value};
  return copy::format_copy(id, copy::Language::en, values);
}

std::string get_days_text(int32_t days) {
  return days == 1 ? get_text(CopyId::unit_day) : format_text(CopyId::unit_days, std::to_string(days));
}

// Alarm stops after's value: 5 s, 10 s or 30 s.
std::string get_rest_alarm_stop_text(int32_t stop_s) {
  return format_text(CopyId::unit_seconds, std::to_string(stop_s));
}

SettingsRow make_stepper_row(RowId id, CopyId label, std::string value, int32_t number, StepLimits limits) {
  return {.id = id,
          .kind = RowKind::stepper,
          .label = get_text(label),
          .value = std::move(value),
          .can_less = number > limits.min,
          .can_more = number < limits.max};
}

SettingsRow make_link_row(RowId id, CopyId label, std::string value) {
  return {.id = id, .kind = RowKind::link, .label = get_text(label), .value = std::move(value)};
}

}  // namespace

std::string get_not_saved_text(journal::JournalState state) {
  if (state == journal::JournalState::unavailable) return get_text(CopyId::storage_unreadable);
  if (state == journal::JournalState::read_only) return get_text(CopyId::storage_read_only);
  return get_text(CopyId::save_failed);
}

namespace {

std::string format_pair(const std::string& first, const std::string& second) {
  const std::array<std::string_view, 2> values{first, second};
  return copy::format_copy(CopyId::value_pair, copy::Language::en, values);
}

std::string get_not_saved_notice(const SettingsInput& input, bool has_failed) {
  return has_failed ? get_not_saved_text(input.journal_state) : std::string();
}

SettingsView make_top(const SettingsInput& input) {
  const history::TrainingSettings& values = input.settings;
  const std::string handles = input.handle_count == 1
                                  ? get_text(CopyId::handles_one)
                                  : format_text(CopyId::handles_count, std::to_string(input.handle_count));
  // "Rings 10 s · Speaker"; Home Assistant's part left out while Off (UX review 2026-12-30: "· Off" read as the whole
  // alarm off).
  const std::string rings = format_text(CopyId::rings_for, get_rest_alarm_stop_text(values.rest_alarm_stop_s));
  SettingsRow rest_alarm = make_link_row(
      RowId::rest_alarm_group, CopyId::settings_rest_alarm,
      input.ha.is_rest_alarm_off && !input.ha.is_rest_alarm_warn ? rings : format_pair(rings, input.ha.rest_alarm));
  rest_alarm.is_value_warn = input.ha.is_rest_alarm_warn;
  SettingsView view;
  view.sections.push_back(
      {.label = get_text(CopyId::settings_training),
       .rows = {make_link_row(RowId::reminders, CopyId::settings_reminders,
                              values.weekly_target == 1
                                  ? get_text(CopyId::day_a_week)
                                  : format_text(CopyId::days_a_week, std::to_string(values.weekly_target))),
                std::move(rest_alarm),
                make_link_row(RowId::equipment, CopyId::settings_equipment,
                              format_pair(format_text(CopyId::plates_count, std::to_string(input.plate_count)),
                                          handles))},
       .notice = get_not_saved_notice(input, input.has_failed)});
  SettingsRow screen = make_link_row(RowId::screen, CopyId::settings_screen,
                                     format_pair(input.screen.brightness, input.screen.is_always_on
                                                                       ? get_text(CopyId::always_on)
                                                                       : format_text(CopyId::off_after, input.screen.timeout)));
  screen.is_value_warn = input.screen.is_auto_dim_warn;
  view.sections.push_back({.label = get_text(CopyId::settings_device),
                           .rows = {std::move(screen),
                                    make_link_row(RowId::media, CopyId::settings_media, input.ha.music_player)},
                           .notice = get_not_saved_notice(input, input.ha.has_failed)});
  view.sections.push_back(
      {.label = get_text(CopyId::settings_connections),
       .rows = {make_link_row(RowId::wifi, CopyId::setup_wifi_title,
                              input.wifi_name.empty() ? get_text(CopyId::not_connected) : input.wifi_name),
                {.id = RowId::home_assistant,
                 .kind = RowKind::link,
                 .label = get_text(CopyId::home_assistant),
                 .value = input.ha_value,
                 .is_value_warn = input.is_ha_warn},
                make_link_row(RowId::server, CopyId::server, input.server_value)}});
  view.sections.push_back(
      {.label = get_text(CopyId::settings_system),
       .rows = {make_link_row(RowId::about, CopyId::about, format_text(CopyId::version_value, input.version))}});
  return view;
}

SettingsView make_reminders(const SettingsInput& input) {
  const history::TrainingSettings& values = input.settings;
  const std::string heads_up =
      values.heads_up_days == 0 ? get_text(CopyId::off) : get_days_text(values.heads_up_days);
  return {.title = get_text(CopyId::settings_reminders),
          .sections = {{.label = {},
                        .rows = {make_stepper_row(RowId::weekly_target, CopyId::weekly_target,
                                                  get_days_text(values.weekly_target), values.weekly_target,
                                                  get_weekly_target_limits()),
                                 make_stepper_row(RowId::remind_after, CopyId::remind_after,
                                                  get_days_text(values.remind_after_days), values.remind_after_days,
                                                  get_remind_after_limits()),
                                 make_stepper_row(RowId::heads_up, CopyId::heads_up, heads_up, values.heads_up_days,
                                                  get_heads_up_limits(values.remind_after_days))},
                        .notice = get_not_saved_notice(input, input.has_failed)}}};
}

SettingsView make_rest_alarm(const SettingsInput& input) {
  const history::TrainingSettings& values = input.settings;
  SettingsRow on_ha = make_link_row(RowId::rest_alarm, CopyId::on_home_assistant, input.ha.rest_alarm);
  on_ha.is_value_warn = input.ha.is_rest_alarm_warn;
  return {.title = get_text(CopyId::settings_rest_alarm),
          .sections = {{.label = {},
                        .rows = {make_stepper_row(RowId::rest_alarm_stop, CopyId::alarm_stops_after,
                                                  get_rest_alarm_stop_text(values.rest_alarm_stop_s),
                                                  get_rest_alarm_stop_index(values.rest_alarm_stop_s),
                                                  {0, static_cast<int32_t>(history::kRestAlarmStopValues.size()) - 1}),
                                 std::move(on_ha)},
                        .notice = get_not_saved_notice(input, input.has_failed || input.ha.has_failed)}}};
}

SettingsView make_equipment(const SettingsInput& input) {
  const std::string handles = input.handle_count == 1
                                  ? get_text(CopyId::handles_one)
                                  : format_text(CopyId::handles_count, std::to_string(input.handle_count));
  return {.title = get_text(CopyId::settings_equipment),
          .sections = {{.label = {},
                        .rows = {make_link_row(RowId::weight_plates, CopyId::weight_plates,
                                               format_text(CopyId::plates_count, std::to_string(input.plate_count))),
                                 make_link_row(RowId::handles, CopyId::handles, handles)}}}};
}

// esp32-music-display's DISPLAY sub-menu in three sections (its "Sub-menu sections").
SettingsView make_screen(const SettingsInput& input) {
  const ScreenValues& screen = input.screen;
  SettingsRow auto_dim = make_link_row(RowId::auto_dim, CopyId::auto_dim, screen.auto_dim);
  auto_dim.is_value_warn = screen.is_auto_dim_warn;
  return {
      .title = get_text(CopyId::settings_screen),
      .sections = {
          {.label = get_text(CopyId::settings_level),
           .rows = {make_link_row(RowId::brightness, CopyId::brightness, screen.brightness),
                    make_link_row(RowId::relative_brightness, CopyId::relative_brightness, screen.relative_brightness),
                    std::move(auto_dim)},
           .notice = screen.notice},
          {.label = get_text(CopyId::settings_screen_off),
           .rows = {{.id = RowId::screen_off_after,
                     .kind = RowKind::stepper,
                     .label = get_text(CopyId::screen_off_after),
                     .value = screen.timeout,
                     .can_less = screen.can_shorten_timeout,
                     .can_more = screen.can_lengthen_timeout},
                    make_link_row(RowId::sleep, CopyId::sleep, screen.sleep),
                    make_link_row(RowId::presence_sensor, CopyId::ha_presence_sensor, screen.presence_sensor)}},
          {.label = get_text(CopyId::settings_look),
           .rows = {{.id = RowId::theme,
                     .kind = RowKind::segmented,
                     .label = get_text(CopyId::theme),
                     .options = {get_text(CopyId::theme_dark), get_text(CopyId::theme_light)},
                     .selected = input.theme == Theme::light ? 1 : 0},
                    {.id = RowId::screen_rotation,
                     .kind = RowKind::segmented,
                     .label = get_text(CopyId::screen_rotation),
                     .options = screen.rotations,
                     .is_figures = true,
                     .selected = screen.rotation_index}}}}};
}

SettingsView make_media(const SettingsInput& input) {
  const HaValues& ha = input.ha;
  return {.title = get_text(CopyId::settings_media),
          .sections = {{.label = get_text(CopyId::settings_player),
                        .rows = {make_link_row(RowId::music_player, CopyId::ha_media_player, ha.music_player),
                                 make_link_row(RowId::media_control, CopyId::ha_media_control, ha.media_control)}},
                       {.label = get_text(CopyId::volume),
                        .rows = {make_link_row(RowId::media_volume, CopyId::ha_media_volume, ha.media_volume),
                                 make_link_row(RowId::media_volume_level, CopyId::ha_media_volume_level,
                                               ha.media_volume_level)},
                        // Under the pickers it is about, in the first screen (not under Trigger buttons, off it).
                        .notice = get_not_saved_notice(input, ha.has_failed)},
                       // TRIGGERS (UX review 2026-12-30: a section rule with no header read as a lost label).
                       {.label = get_text(CopyId::triggers),
                        .rows = {make_link_row(RowId::trigger_buttons, CopyId::trigger_buttons, ha.trigger_buttons)}}}};
}

}  // namespace

SettingsView make_settings_view(const SettingsInput& input, SettingsGroup group) {
  switch (group) {
    case SettingsGroup::reminders: return make_reminders(input);
    case SettingsGroup::rest_alarm: return make_rest_alarm(input);
    case SettingsGroup::equipment: return make_equipment(input);
    case SettingsGroup::screen: return make_screen(input);
    case SettingsGroup::media: return make_media(input);
    case SettingsGroup::top: break;
  }
  return make_top(input);
}

}  // namespace settings::ui
