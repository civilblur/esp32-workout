#pragma once
// What the SETTINGS tab shows (Settings.dc.html), as plain data: no LVGL.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "journal/model/record.h"
#include "history/model/training_settings.h"
#include "settings/model/settings_rules.h"

namespace settings::ui {

enum class RowKind { stepper, link, segmented };
enum class RowId {
  weekly_target,
  remind_after,
  heads_up,
  rest_alarm_stop,
  weight_plates,
  handles,
  brightness,
  auto_dim,
  screen_off_after,
  sleep,
  presence_sensor,
  theme,
  screen_rotation,
  notify,
  music_player,
  media_control,  // Playback control
  media_volume,   // Volume control
  trigger_buttons,
  rest_alarm,
  wifi,
  home_assistant,
  server,
  about
};

struct SettingsRow {
  RowId id;
  RowKind kind;
  std::string label;
  std::string value = {};  // a stepper's and a link's; the Wi-Fi row's may be a network's name
  bool is_value_warn = false;  // a link's value in warn (Home Assistant unreachable, Auto-dim that can never show)
  bool can_less = false;
  bool can_more = false;
  std::vector<std::string> options = {};  // a segmented row's
  bool is_figures = false;  // a segmented row of numbers (0°, 90°): without the button's letter tracking
  int32_t selected = 0;
  std::function<void()> on_less = {};
  std::function<void()> on_more = {};
  std::function<void()> on_tap = {};  // a link's; empty: the row takes no tap
  std::function<void(int32_t)> on_select = {};
};

struct SettingsSection {
  std::string label;
  std::vector<SettingsRow> rows;
  std::string notice = {};  // under the rows, in warn; empty: none
};

struct SettingsView {
  std::vector<SettingsSection> sections;
};

// SCREEN's values (display/ui/screen_views.h, made by the app: this slice doesn't know the screen's rules).
struct ScreenValues {
  std::string brightness;
  std::string auto_dim;
  std::string timeout;
  bool can_shorten_timeout = false;
  bool can_lengthen_timeout = false;
  std::string sleep;
  std::string presence_sensor;  // the presence sensor's name, or Off
  std::string notice;  // under the section, in warn; empty: none
  bool is_auto_dim_warn = false;  // the Auto-dim row's value in warn: the screen is off before it would dim
  std::vector<std::string> rotations;  // Screen rotation's segments ("0°" … "270°")
  int32_t rotation_index = 0;          // the selected one
};

// HOME ASSISTANT's values (made by the app from the ha_settings and trigger records: this slice doesn't know them).
struct HaValues {
  std::string notify;           // the notify action's name, or None
  std::string music_player;     // the media player's name, or None
  std::string media_control;    // the Playback control's name, Same as media player, or None
  std::string media_volume;     // the Volume control's name, Same as media player, or None
  std::string trigger_buttons;  // None yet, 1 button, {0} buttons
  std::string rest_alarm;       // Off, Notify, Speaker, or what is missing (Not paired, …)
  bool is_rest_alarm_warn = false;  // rest_alarm says what is missing
  bool has_failed = false;      // a pick of one of the rows was refused: the section's not-saved line
};

struct SettingsInput {
  history::TrainingSettings settings;
  int32_t plate_count = 0;    // weight plates owned
  int32_t handle_count = 0;  // handles owned
  std::string wifi_name;     // the joined network's; empty: not connected
  std::string server_value;  // the sync state's words
  std::string ha_value;      // the host, the Home Assistant status, or Not logged in
  bool is_ha_warn = false;   // ha_value in warn
  Theme theme = Theme::dark;
  ScreenValues screen;
  HaValues ha;
  std::string version;  // "1.2.3"
  bool has_failed = false;  // the last change was not saved
  journal::JournalState journal_state = journal::JournalState::ok;
};

// What an editor says when a write failed: "Try again", or why a retry can never work (the journal takes nothing).
std::string get_not_saved_text(journal::JournalState state);

SettingsView make_settings_view(const SettingsInput& input);

}  // namespace settings::ui
