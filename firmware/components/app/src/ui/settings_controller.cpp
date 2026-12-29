// SettingsController: see settings_controller.h.
#include "settings_controller.h"

#include <algorithm>
#include <utility>

#include "display/model/screen_rotation.h"
#include "display/model/screen_timeout.h"
#include "display/ui/presence_views.h"
#include "display/ui/screen_views.h"
#include "entity_picker_opening.h"
#include "history/model/training_settings.h"
#include "home_assistant/ui/ha_settings_views.h"
#include "home_assistant/ui/ha_view.h"
#include "home_assistant/ui/rest_alarm_views.h"
#include "settings/ui/settings_page.h"
#include "sync/ui/sync_status_text.h"
#include "synced_clock_text.h"
#include "trigger/model/trigger_record.h"
#include "trigger/ui/trigger_views.h"
#include "ui_kit/tokens.h"
#include "ui_kit/version_text.h"

namespace app::ui {
namespace {

using settings::SettingKey;
using settings::ui::RowId;

constexpr uint32_t kWriteAfterMs = 1500;  // after the last tap

}  // namespace

SettingsController::SettingsController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks)
    : ports_(ports), ha_settings_(ha_settings), picker_source_(ports_.home_assistant), hooks_(std::move(hooks)) {}

SettingsController::~SettingsController() { *alive_ = false; }

void SettingsController::show(lv_obj_t* content) {
  const bool is_leaving = content_ != nullptr && content == nullptr;
  content_ = content;
  if (content_ != nullptr) settings::ui::fill_settings(content_, make_view());
  if (is_leaving) write();
}

void SettingsController::refresh() {
  if (content_ != nullptr) settings::ui::update_settings(content_, make_view());
}

void SettingsController::restore_scroll() {
  if (content_ != nullptr) settings::ui::set_settings_scroll(content_, kept_scroll_);
}

void SettingsController::keep_scroll() {
  if (content_ != nullptr) kept_scroll_ = settings::ui::get_settings_scroll(content_);
}

history::TrainingSettings SettingsController::get_values() const {
  return draft_ ? *draft_ : ports_.training.get_state().settings;
}

settings::ui::SettingsView SettingsController::make_view() {
  const history::TrainingState& state = ports_.training.get_state();
  settings::ui::SettingsInput input;
  input.settings = get_values();
  for (const session::WeightPlate& plate : state.plates) input.plate_count += plate.is_hidden ? 0 : plate.count;
  for (const session::Handle& handle : state.handles) input.handle_count += handle.is_hidden ? 0 : handle.count;
  input.wifi_name = ports_.network.get_current_ssid();
  const server_sync::SyncStatus sync = ports_.sync.get_status();
  input.server_value = server_sync::make_server_value(sync, get_synced_clock_text(sync));
  const home_assistant::HaRowValue ha = home_assistant::make_ha_row_value(ports_.home_assistant);
  input.ha_value = ha.text;
  input.is_ha_warn = ha.is_warn;
  // The appearance on show: it holds also when the theme could not be saved.
  input.theme = ui_kit::get_appearance() == ui_kit::Appearance::light ? settings::Theme::light : settings::Theme::dark;
  const display::ui::ScreenRows screen = display::ui::make_screen_rows(ports_.screen);
  input.screen = {.brightness = screen.brightness,
                  .auto_dim = screen.auto_dim,
                  .timeout = screen.timeout,
                  .can_shorten_timeout = screen.can_shorten_timeout,
                  .can_lengthen_timeout = screen.can_lengthen_timeout,
                  .sleep = screen.sleep,
                  .presence_sensor = display::ui::make_presence_sensor_row_text(ha_settings_.get_choices()),
                  .notice = screen.notice,
                  .is_auto_dim_warn = !screen.notice.empty(),
                  .rotations = screen.rotations,
                  .rotation_index = screen.rotation_index};
  const home_assistant::HaSettings ha_settings = ha_settings_.get_settings();
  const home_assistant::HaRowValue rest_alarm = home_assistant::make_rest_alarm_row_value(
      ha_settings, ports_.sync.get_server_address().has_value(),
      history::get_rest_alarm(ports_.training.get_state().settings));
  input.ha = {.notify = home_assistant::make_notify_row_text(ha_settings.notify_action),
              .music_player = home_assistant::make_music_player_row_text(ha_settings.media_player),
              .media_control = home_assistant::make_media_entity_row_text(ha_settings.media_control,
                                                                          ha_settings.media_player.has_value()),
              .media_volume = home_assistant::make_media_entity_row_text(ha_settings.media_volume,
                                                                         ha_settings.media_player.has_value()),
              .trigger_buttons = trigger::ui::make_trigger_buttons_row_text(ha_settings_.get_triggers().size()),
              .rest_alarm = rest_alarm.text,
              .is_rest_alarm_warn = rest_alarm.is_warn,
              .has_failed = has_ha_failed_};
  input.version = ui_kit::get_version_text();
  input.has_failed = has_failed_;
  input.journal_state = ports_.training.get_status().state;

  settings::ui::SettingsView view = settings::ui::make_settings_view(input);
  const std::weak_ptr<bool> alive = alive_;
  const bool has_player = ha_settings.media_player.has_value();
  const auto stepper = [this, alive](SettingKey key, int32_t delta) {
    return [this, alive, key, delta] {
      if (!alive.expired()) step(key, delta);
    };
  };
  for (settings::ui::SettingsSection& section : view.sections) {
    for (settings::ui::SettingsRow& row : section.rows) {
      switch (row.id) {
        case RowId::weekly_target:
          row.on_less = stepper(SettingKey::weekly_target, -1);
          row.on_more = stepper(SettingKey::weekly_target, 1);
          break;
        case RowId::remind_after:
          row.on_less = stepper(SettingKey::remind_after, -1);
          row.on_more = stepper(SettingKey::remind_after, 1);
          break;
        case RowId::heads_up:
          row.on_less = stepper(SettingKey::heads_up, -1);
          row.on_more = stepper(SettingKey::heads_up, 1);
          break;
        case RowId::rest_alarm_stop:
          row.on_less = stepper(SettingKey::rest_alarm_stop, -1);
          row.on_more = stepper(SettingKey::rest_alarm_stop, 1);
          break;
        case RowId::brightness:
        case RowId::auto_dim:
        case RowId::sleep:
        case RowId::presence_sensor: {
          const display::ui::ScreenPage page = row.id == RowId::brightness ? display::ui::ScreenPage::brightness
                                               : row.id == RowId::auto_dim ? display::ui::ScreenPage::auto_dim
                                               : row.id == RowId::sleep    ? display::ui::ScreenPage::sleep
                                                                           : display::ui::ScreenPage::presence_sensor;
          row.on_tap = [this, alive, page] {
            if (alive.expired() || !hooks_.open_screen_page) return;
            open_page([open = hooks_.open_screen_page, page] { open(page); });
          };
          break;
        }
        case RowId::screen_off_after:
          row.on_less = [this, alive] {
            if (!alive.expired()) step_timeout(-1);
          };
          row.on_more = [this, alive] {
            if (!alive.expired()) step_timeout(1);
          };
          break;
        case RowId::theme:
          row.on_select = [this, alive](int32_t index) {
            if (!alive.expired()) set_theme(index);
          };
          break;
        case RowId::screen_rotation:
          row.on_select = [this, alive](int32_t index) {
            if (!alive.expired()) set_rotation(index);
          };
          break;
        case RowId::about:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_about);
          };
          break;
        case RowId::weight_plates:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_plates);
          };
          break;
        case RowId::handles:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_handles);
          };
          break;
        case RowId::wifi:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_wifi);
          };
          break;
        case RowId::server:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_server);
          };
          break;
        case RowId::home_assistant:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_home_assistant);
          };
          break;
        case RowId::notify:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page([this] { open_notify_picker(); });
          };
          break;
        case RowId::music_player:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page([this] { open_music_player_picker(); });
          };
          break;
        // No Media player: no music controls, the two rows read None and take no tap.
        case RowId::media_control:
          if (!has_player) break;
          row.on_tap = [this, alive] {
            if (!alive.expired()) {
              open_page([this] { open_media_entity_picker(home_assistant::MediaEntityRow::control); });
            }
          };
          break;
        case RowId::media_volume:
          if (!has_player) break;
          row.on_tap = [this, alive] {
            if (!alive.expired()) {
              open_page([this] { open_media_entity_picker(home_assistant::MediaEntityRow::volume); });
            }
          };
          break;
        case RowId::trigger_buttons:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_trigger_buttons);
          };
          break;
        case RowId::rest_alarm:
          row.on_tap = [this, alive] {
            if (!alive.expired()) open_page(hooks_.open_rest_alarm);
          };
          break;
      }
    }
  }
  return view;
}

void SettingsController::step(SettingKey key, int32_t delta) {
  const history::TrainingSettings before = get_values();
  const history::TrainingSettings after = settings::step_setting(before, key, delta);
  has_failed_ = false;
  if (after != before) {
    draft_ = after;
    ++edit_;
    post_write();
  }
  refresh();
}

// Screen off after: stored in NVS `display` at once (a device setting, not a record).
void SettingsController::step_timeout(int32_t delta) {
  ports_.screen.write_timeout_s(display::step_timeout_s(ports_.screen.get_timeout_s(), delta));
  refresh();
}

// Writes kWriteAfterMs from now; a newer call takes this one's place.
void SettingsController::post_write() {
  ports_.scheduler.post_delayed_job(kWriteAfterMs, [this, alive = std::weak_ptr<bool>(alive_), timer = ++timer_] {
    if (!alive.expired() && timer == timer_) write();
  });
}

void SettingsController::write() {
  if (!draft_ || edit_ == sent_) return;
  sent_ = edit_;
  ++timer_;  // a waiting write is this one
  ports_.training.save({settings::to_settings_record(*draft_, ports_.record_time())},
                       [this, alive = std::weak_ptr<bool>(alive_), edit = edit_](shared::Result<void> result) {
                         if (!alive.expired()) on_written(edit, result);
                       });
}

// A change made since the write was sent has its own write coming: this answer then says nothing.
void SettingsController::on_written(uint32_t edit, const shared::Result<void>& result) {
  if (edit != edit_) return;
  if (!result && result.error() == shared::Error::busy) {  // a set being logged
    sent_ = 0;
    post_write();
    return;
  }
  draft_.reset();
  has_failed_ = !result;
  refresh();
}

void SettingsController::set_theme(int32_t index) {
  const settings::Theme theme = index == 1 ? settings::Theme::light : settings::Theme::dark;
  if (!settings::write_theme(ports_.store, theme) && ports_.log) ports_.log("settings: theme not saved");
  ui_kit::set_appearance(theme == settings::Theme::light ? ui_kit::Appearance::light : ui_kit::Appearance::dark);
  // Not inside the segment's own event: it goes with its screen.
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired() || content_ == nullptr) return;
    keep_scroll();
    if (hooks_.rebuild) hooks_.rebuild();
    restore_scroll();
  });
}

// Screen rotation (GLOSSARY): stored in NVS `display` and turned at once (ScreenService::write_rotation_deg). The
// segment fires as the finger lifts; the turn waits for the next job, out of the segment's own event. Nothing is
// rebuilt: the screen is square, so the list keeps its place.
void SettingsController::set_rotation(int32_t index) {
  const int32_t last = static_cast<int32_t>(display::kScreenRotationsDeg.size()) - 1;
  const int32_t rotation_deg = display::kScreenRotationsDeg[static_cast<size_t>(std::clamp<int32_t>(index, 0, last))];
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_), rotation_deg] {
    if (!alive.expired()) ports_.screen.write_rotation_deg(rotation_deg);
  });
}

// Another page in the tab's place, not inside the row's own event. A second tap finds the tab gone.
void SettingsController::open_page(std::function<void()> open) {
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_), open = std::move(open)] {
    if (alive.expired() || content_ == nullptr) return;
    keep_scroll();
    if (open) open();
  });
}

void SettingsController::open_picker(const home_assistant::PickerSpec& spec, std::optional<std::string> selected_id,
                                     std::function<void(std::optional<home_assistant::EntityOption>)> on_pick) {
  open_owned_picker(lv_screen_active(),
                    {.source = picker_source_,
                     .scheduler = ports_.scheduler,
                     .alive = alive_,
                     .open_ha_page = [this] { open_page(hooks_.open_home_assistant); }},
                    spec, std::move(selected_id), std::move(on_pick));
}

// The pick is in use at once (the row shows it); a failed save puts the record's back (HaSettingsController).
void SettingsController::open_notify_picker() {
  std::optional<std::string> selected = ha_settings_.get_settings().notify_action;
  open_picker(home_assistant::make_notify_picker_spec(), std::move(selected),
              [this](std::optional<home_assistant::EntityOption> option) {
                std::optional<std::string> action;
                if (option) action = std::string(option->entity_id);
                log_choice(action ? "settings: notify action set" : "settings: no notify action");
                ha_settings_.change_settings(
                    [&action](home_assistant::HaSettings& settings) { settings.notify_action = action; },
                    make_ha_written());
                refresh();
              });
}

void SettingsController::open_music_player_picker() {
  const std::optional<home_assistant::EntityOption> player = ha_settings_.get_settings().media_player;
  std::optional<std::string> selected;
  if (player) selected = std::string(player->entity_id);
  open_picker(home_assistant::make_music_player_picker_spec(), std::move(selected),
              [this](std::optional<home_assistant::EntityOption> option) {
                log_choice(option ? "settings: music player set" : "settings: no music player");
                ha_settings_.change_settings(
                    [&option](home_assistant::HaSettings& settings) { settings.media_player = std::move(option); },
                    make_ha_written());
                refresh();
              });
}

// Same as media player (the pinned row) empties the choice.
void SettingsController::open_media_entity_picker(home_assistant::MediaEntityRow row) {
  const bool is_control = row == home_assistant::MediaEntityRow::control;
  const home_assistant::HaSettings settings = ha_settings_.get_settings();
  const std::optional<home_assistant::EntityOption>& entity = is_control ? settings.media_control : settings.media_volume;
  std::optional<std::string> selected;
  if (entity) selected = std::string(entity->entity_id);
  open_picker(home_assistant::make_media_entity_picker_spec(row, settings.media_player), std::move(selected),
              [this, is_control](std::optional<home_assistant::EntityOption> option) {
                log_choice(is_control ? (option ? "settings: playback control set" : "settings: playback control default")
                                      : (option ? "settings: volume control set" : "settings: volume control default"));
                ha_settings_.change_settings(
                    [&option, is_control](home_assistant::HaSettings& settings) {
                      (is_control ? settings.media_control : settings.media_volume) = std::move(option);
                    },
                    make_ha_written());
                refresh();
              });
}

// A pick's answer: refused, HOME ASSISTANT says so under its rows (the row shows the record's value again).
std::function<void(shared::Result<void>)> SettingsController::make_ha_written() {
  has_ha_failed_ = false;
  return [this, alive = std::weak_ptr<bool>(alive_)](shared::Result<void> result) {
    if (alive.expired()) return;
    if (!result) log_choice("settings: Home Assistant choice not saved");
    ports_.scheduler.post_job([this, alive, has_failed = !result.has_value()] {
      if (alive.expired()) return;
      has_ha_failed_ = has_failed;
      refresh();
    });
  };
}

void SettingsController::log_choice(std::string_view line) const {
  if (ports_.log) ports_.log(line);
}

}  // namespace app::ui
