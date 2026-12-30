// SettingsController: see settings_controller.h.
#include "settings_controller.h"

#include <algorithm>
#include <utility>

#include "copy/copy.h"
#include "display/model/screen_rotation.h"
#include "display/ui/light_follow_views.h"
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
using settings::ui::SettingsGroup;

constexpr uint32_t kWriteAfterMs = 1500;  // after the last tap

}  // namespace

SettingsController::SettingsController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks)
    : ports_(ports), ha_settings_(ha_settings), picker_source_(ports_.home_assistant), hooks_(std::move(hooks)) {}

SettingsController::~SettingsController() { *alive_ = false; }

void SettingsController::show(lv_obj_t* content) {
  const bool is_leaving = content_ != nullptr && content == nullptr;
  content_ = content;
  if (content_ != nullptr) {
    // The tab comes back on its own list (GLOSSARY "Settings group").
    group_ = SettingsGroup::top;
    column_ = nullptr;
    settings::ui::fill_settings(content_, make_view(SettingsGroup::top));
  }
  if (is_leaving) write();
}

void SettingsController::refresh() {
  if (content_ != nullptr) settings::ui::update_settings(content_, make_view(SettingsGroup::top));
  if (column_ != nullptr) settings::ui::update_settings_group(column_, make_view(group_));
}

void SettingsController::restore_scroll() {
  if (content_ != nullptr) settings::ui::set_settings_scroll(content_, kept_scroll_);
}

void SettingsController::keep_scroll() {
  if (content_ != nullptr) kept_scroll_ = settings::ui::get_settings_scroll(content_);
  if (column_ != nullptr) group_scroll_ = lv_obj_get_scroll_y(column_);
}

void SettingsController::open_group(SettingsGroup group) {
  group_ = group;
  show_group(0);
}

void SettingsController::adopt_screen(lv_obj_t* active) {
  if (column_ != nullptr && lv_obj_get_screen(column_) != active) write();
}

void SettingsController::reopen_group() {
  if (group_ != SettingsGroup::top) show_group(group_scroll_);
}

// The group's page in place of the tab (or of one of its pages); ‹ goes back to the tab's list.
void SettingsController::show_group(int32_t scroll_y) {
  const std::weak_ptr<bool> alive = alive_;
  const ui_kit::Page page = settings::ui::open_settings_group(
      make_view(group_),
      [this, alive] {
        if (alive.expired()) return;
        // Not inside the back button's own event: it goes with its screen.
        ports_.scheduler.post_job([this, alive] {
          if (alive.expired() || column_ == nullptr) return;  // a second tap
          column_ = nullptr;
          group_ = SettingsGroup::top;
          write();
          if (hooks_.on_close) hooks_.on_close();
        });
      },
      std::string(copy::get_copy(copy::CopyId::back, copy::Language::en)));
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(page.screen, 0));
  column_ = page.column;
  // The page goes with its screen (one of its pages took its place, or the tab came back): its column is no list to
  // update any more.
  struct Watch {
    std::weak_ptr<bool> alive;
    SettingsController* self;
  };
  lv_obj_add_event_cb(
      column_,
      [](lv_event_t* e) {
        auto* watch = static_cast<Watch*>(lv_event_get_user_data(e));
        if (!watch->alive.expired() && watch->self->column_ == lv_event_get_target_obj(e)) {
          watch->self->column_ = nullptr;
        }
        delete watch;
      },
      LV_EVENT_DELETE, new Watch{alive, this});
  group_scroll_ = scroll_y;
  lv_obj_update_layout(column_);
  lv_obj_scroll_to_y(column_, scroll_y, LV_ANIM_OFF);
}

history::TrainingSettings SettingsController::get_values() const {
  return draft_ ? *draft_ : ports_.training.get_state().settings;
}

settings::ui::SettingsView SettingsController::make_view(SettingsGroup group) {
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
                  .relative_brightness = display::ui::make_relative_brightness_row_text(ha_settings_.get_choices()),
                  .auto_dim = screen.auto_dim,
                  .timeout = screen.timeout,
                  .is_always_on = ports_.screen.get_timeout_s() == 0,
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
  input.ha = {.music_player = home_assistant::make_music_player_row_text(ha_settings.media_player),
              .has_player = home_assistant::has_media_player(ha_settings),
              .media_control = home_assistant::make_media_entity_row_text(
                  ha_settings.media_control, home_assistant::has_media_player(ha_settings)),
              .media_volume = home_assistant::make_media_entity_row_text(
                  ha_settings.media_volume, home_assistant::has_media_player(ha_settings)),
              .media_volume_level = home_assistant::make_volume_level_row_text(ha_settings),
              .trigger_buttons = trigger::ui::make_trigger_buttons_row_text(ha_settings_.get_triggers().size()),
              .rest_alarm = rest_alarm.text,
              .is_rest_alarm_warn = rest_alarm.is_warn,
              .is_rest_alarm_off = ha_settings.ha_rest_alarm == home_assistant::HaRestAlarm::off,
              .has_failed = has_ha_failed_};
  input.version = ui_kit::get_version_text();
  input.has_failed = has_failed_;
  input.journal_state = ports_.training.get_status().state;

  settings::ui::SettingsView view = settings::ui::make_settings_view(input, group);
  const std::weak_ptr<bool> alive = alive_;
  const bool has_player = home_assistant::has_media_player(ha_settings);
  const auto stepper = [this, alive](SettingKey key, int32_t delta) {
    return [this, alive, key, delta] {
      if (!alive.expired()) step(key, delta);
    };
  };
  for (settings::ui::SettingsSection& section : view.sections) {
    for (settings::ui::SettingsRow& row : section.rows) {
      switch (row.id) {
        case RowId::reminders:
        case RowId::rest_alarm_group:
        case RowId::equipment:
        case RowId::screen:
        case RowId::media: {
          const SettingsGroup opened = row.id == RowId::reminders          ? SettingsGroup::reminders
                                       : row.id == RowId::rest_alarm_group ? SettingsGroup::rest_alarm
                                       : row.id == RowId::equipment        ? SettingsGroup::equipment
                                       : row.id == RowId::screen           ? SettingsGroup::screen
                                                                           : SettingsGroup::media;
          row.on_tap = [this, alive, opened] {
            if (!alive.expired()) open_page([this, opened] { open_group(opened); });
          };
          break;
        }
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
        case RowId::relative_brightness:
        case RowId::auto_dim:
        case RowId::sleep:
        case RowId::presence_sensor: {
          const display::ui::ScreenPage page =
              row.id == RowId::brightness            ? display::ui::ScreenPage::brightness
              : row.id == RowId::relative_brightness ? display::ui::ScreenPage::relative_brightness
              : row.id == RowId::auto_dim            ? display::ui::ScreenPage::auto_dim
              : row.id == RowId::sleep               ? display::ui::ScreenPage::sleep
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
        case RowId::media_volume_level:
          if (!has_player) break;
          row.on_tap = [this, alive] {
            if (!alive.expired()) {
              open_page([this] { open_media_entity_picker(home_assistant::MediaEntityRow::level); });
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
    if (alive.expired()) return;
    if (column_ != nullptr) {  // the Screen group: its page again, where it was
      keep_scroll();
      reopen_group();
      return;
    }
    if (content_ == nullptr) return;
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

// Another page in the tab's (or the group's) place, not inside the row's own event. A second tap finds the list gone.
// A picker opens over the list: it stays.
void SettingsController::open_page(std::function<void()> open) {
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_), open = std::move(open)] {
    if (alive.expired() || (content_ == nullptr && column_ == nullptr)) return;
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

// Same as media player (Same as volume control for the Volume level: the pinned row) empties the choice.
void SettingsController::open_media_entity_picker(home_assistant::MediaEntityRow row) {
  using home_assistant::HaSettings;
  using home_assistant::MediaEntityRow;
  const HaSettings settings = ha_settings_.get_settings();
  std::optional<home_assistant::EntityOption> HaSettings::* member =
      row == MediaEntityRow::control ? &HaSettings::media_control
      : row == MediaEntityRow::volume ? &HaSettings::media_volume
                                      : &HaSettings::media_volume_level;
  const std::string_view name = row == MediaEntityRow::control  ? "playback control"
                                : row == MediaEntityRow::volume ? "volume control"
                                                                : "volume level";
  std::optional<std::string> selected;
  if (settings.*member) selected = std::string((settings.*member)->entity_id);
  open_picker(row == MediaEntityRow::level ? home_assistant::make_volume_level_picker_spec(settings)
                                           : home_assistant::make_media_entity_picker_spec(row, settings.media_player),
              std::move(selected),
              [this, member, name](std::optional<home_assistant::EntityOption> option) {
                log_choice(std::string("settings: ") + std::string(name) + (option ? " set" : " default"));
                ha_settings_.change_settings(
                    [&option, member](HaSettings& settings) { settings.*member = std::move(option); }, make_ha_written());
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
