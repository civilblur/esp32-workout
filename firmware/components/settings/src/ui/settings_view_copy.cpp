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

// Alarm stops after's value: 5 s, 10 s, 30 s or Never.
std::string get_rest_alarm_stop_text(int32_t stop_s) {
  if (stop_s == history::kRestAlarmStopNever) return get_text(CopyId::never);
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

SettingsView make_settings_view(const SettingsInput& input) {
  const history::TrainingSettings& values = input.settings;
  const std::string heads_up =
      values.heads_up_days == 0 ? get_text(CopyId::off) : get_days_text(values.heads_up_days);
  const std::string handles = input.handle_count == 1
                                  ? get_text(CopyId::handles_one)
                                  : format_text(CopyId::handles_count, std::to_string(input.handle_count));

  SettingsView view;
  view.sections.push_back(
      {.label = get_text(CopyId::settings_training),
       .rows = {make_stepper_row(RowId::weekly_target, CopyId::weekly_target, get_days_text(values.weekly_target),
                                 values.weekly_target, get_weekly_target_limits()),
                make_stepper_row(RowId::remind_after, CopyId::remind_after, get_days_text(values.remind_after_days),
                                 values.remind_after_days, get_remind_after_limits()),
                make_stepper_row(RowId::heads_up, CopyId::heads_up, heads_up, values.heads_up_days,
                                 get_heads_up_limits(values.remind_after_days)),
                make_stepper_row(RowId::rest_alarm_stop, CopyId::alarm_stops_after,
                                 get_rest_alarm_stop_text(values.rest_alarm_stop_s),
                                 get_rest_alarm_stop_index(values.rest_alarm_stop_s),
                                 {0, static_cast<int32_t>(history::kRestAlarmStopValues.size()) - 1})},
       .notice = input.has_failed ? get_not_saved_text(input.journal_state) : std::string()});
  view.sections.push_back(
      {.label = get_text(CopyId::settings_equipment),
       .rows = {make_link_row(RowId::weight_plates, CopyId::weight_plates,
                              format_text(CopyId::plates_count, std::to_string(input.plate_count))),
                make_link_row(RowId::handles, CopyId::handles, handles)}});
  const ScreenValues& screen = input.screen;
  view.sections.push_back(
      {.label = get_text(CopyId::settings_screen),
       .rows = {make_link_row(RowId::brightness, CopyId::brightness, screen.brightness),
                [&screen] {
                  SettingsRow row = make_link_row(RowId::auto_dim, CopyId::auto_dim, screen.auto_dim);
                  row.is_value_warn = screen.is_auto_dim_warn;
                  return row;
                }(),
                {.id = RowId::screen_off_after,
                 .kind = RowKind::stepper,
                 .label = get_text(CopyId::screen_off_after),
                 .value = screen.timeout,
                 .can_less = screen.can_shorten_timeout,
                 .can_more = screen.can_lengthen_timeout},
                make_link_row(RowId::sleep, CopyId::sleep, screen.sleep),
                make_link_row(RowId::presence_sensor, CopyId::ha_presence_sensor, screen.presence_sensor),
                {.id = RowId::theme,
                 .kind = RowKind::segmented,
                 .label = get_text(CopyId::theme),
                 .options = {get_text(CopyId::theme_dark), get_text(CopyId::theme_light)},
                 .selected = input.theme == Theme::light ? 1 : 0},
                {.id = RowId::screen_rotation,
                 .kind = RowKind::segmented,
                 .label = get_text(CopyId::screen_rotation),
                 .options = screen.rotations,
                 .is_figures = true,
                 .selected = screen.rotation_index}},
       .notice = screen.notice});
  view.sections.push_back({.label = get_text(CopyId::home_assistant),
                           .rows = {make_link_row(RowId::notify, CopyId::ha_notify_action, input.ha.notify),
                                    make_link_row(RowId::music_player, CopyId::ha_media_player, input.ha.music_player),
                                    make_link_row(RowId::media_control, CopyId::ha_media_control,
                                                  input.ha.media_control),
                                    make_link_row(RowId::media_volume, CopyId::ha_media_volume, input.ha.media_volume),
                                    make_link_row(RowId::trigger_buttons, CopyId::trigger_buttons,
                                                  input.ha.trigger_buttons),
                                    [&input] {
                                      SettingsRow row =
                                          make_link_row(RowId::rest_alarm, CopyId::rest_alarm_ha, input.ha.rest_alarm);
                                      row.is_value_warn = input.ha.is_rest_alarm_warn;
                                      return row;
                                    }()},
                           .notice = input.ha.has_failed ? get_not_saved_text(input.journal_state) : std::string()});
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

}  // namespace settings::ui
