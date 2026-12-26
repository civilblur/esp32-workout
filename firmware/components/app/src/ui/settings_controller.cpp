// SettingsController: see settings_controller.h.
#include "settings_controller.h"

#include <utility>

#include "display/model/screen_timeout.h"
#include "display/model/ha_choices.h"
#include "display/ui/presence_views.h"
#include "display/ui/screen_views.h"
#include "home_assistant/ui/ha_view.h"
#include "settings/ui/settings_page.h"
#include "sync/ui/sync_status_text.h"
#include "synced_clock_text.h"
#include "ui_kit/tokens.h"
#include "ui_kit/version_text.h"

namespace app::ui {
namespace {

using settings::SettingKey;
using settings::ui::RowId;

constexpr uint32_t kWriteAfterMs = 1500;  // after the last tap

}  // namespace

SettingsController::SettingsController(const AppPorts& ports, Hooks hooks) : ports_(ports), hooks_(std::move(hooks)) {}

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
                  .wake_on_presence = display::ui::make_wake_on_presence_row_text(
                      display::read_ha_choices(shared::SettingsStore{ports_.display_store})),
                  .notice = screen.notice,
                  .is_auto_dim_warn = !screen.notice.empty()};
  input.version = ui_kit::get_version_text();
  input.has_failed = has_failed_;
  input.journal_state = ports_.training.get_status().state;

  settings::ui::SettingsView view = settings::ui::make_settings_view(input);
  const std::weak_ptr<bool> alive = alive_;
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
        case RowId::brightness:
        case RowId::auto_dim:
        case RowId::sleep:
        case RowId::wake_on_presence: {
          const display::ui::ScreenPage page = row.id == RowId::brightness ? display::ui::ScreenPage::brightness
                                               : row.id == RowId::auto_dim ? display::ui::ScreenPage::auto_dim
                                               : row.id == RowId::sleep    ? display::ui::ScreenPage::sleep
                                                                           : display::ui::ScreenPage::wake_on_presence;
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

// Another page in the tab's place, not inside the row's own event. A second tap finds the tab gone.
void SettingsController::open_page(std::function<void()> open) {
  ports_.scheduler.post_job([this, alive = std::weak_ptr<bool>(alive_), open = std::move(open)] {
    if (alive.expired() || content_ == nullptr) return;
    keep_scroll();
    if (open) open();
  });
}

}  // namespace app::ui
