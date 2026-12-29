#pragma once
// The SETTINGS tab (internal to the app slice): builds the view from the training store, the network and the device's
// own settings, and writes what is changed. It lives as long as the frame, so a write still waiting survives a change
// of tab. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "display/ui/screen_views.h"
#include "history/model/training_settings.h"
#include "home_assistant/service/entity_picker_source.h"
#include "home_assistant/ui/ha_settings_views.h"
#include "lvgl.h"
#include "settings/ui/settings_view.h"

namespace app::ui {

class SettingsController {
 public:
  struct Hooks {
    std::function<void()> rebuild;     // the tab's screen again (another theme), or the group's page
    // A group's page loaded (its status bar: the frame goes); ‹ on it (the group is top again: the tab comes back).
    std::function<void(lv_obj_t* status_bar)> on_page = {};
    std::function<void()> on_close = {};
    std::function<void()> open_about;  // the About page takes the tab's place
    std::function<void()> open_plates = {};    // so does Weight plates
    std::function<void()> open_handles = {};  // and Handles
    std::function<void()> open_wifi = {};     // and Wi-Fi
    std::function<void()> open_server = {};   // and Server
    std::function<void()> open_home_assistant = {};  // and Home Assistant
    // Brightness, Relative brightness, Auto-dim, Sleep or Presence sensor.
    std::function<void(display::ui::ScreenPage)> open_screen_page = {};
    std::function<void()> open_trigger_buttons = {};  // and the trigger buttons page
    std::function<void()> open_rest_alarm = {};       // and the Rest alarm on Home Assistant page
  };

  // ha_settings: the Home Assistant settings the SCREEN and HOME ASSISTANT rows show, and Notify's and Music
  // player's pickers write (in the entity picker over the tab); AppController's, which outlives this.
  SettingsController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks);
  ~SettingsController();
  SettingsController(const SettingsController&) = delete;
  SettingsController& operator=(const SettingsController&) = delete;

  // SETTINGS' content area on show (empty), or nullptr for another tab or screen: an unwritten change is written then.
  void show(lv_obj_t* content);
  void refresh();  // the view in place
  // Puts the list back where it was when it was last left for a rebuild or another page.
  void restore_scroll();
  // The group whose page shows, or was left for one of its pages (top: the tab's own list; GLOSSARY "Settings
  // group"). open_group loads its page; a page it opened comes back to it with reopen_group, at its scroll.
  settings::ui::SettingsGroup get_group() const { return group_; }
  void open_group(settings::ui::SettingsGroup group);
  void reopen_group();
  // Another screen took the group page's place (one of its pages, another tab, the session): an unwritten change is
  // written then, as when the tab is left.
  void adopt_screen(lv_obj_t* active);

 private:
  settings::ui::SettingsView make_view(settings::ui::SettingsGroup group);
  void show_group(int32_t scroll_y);
  history::TrainingSettings get_values() const;
  void step(settings::SettingKey key, int32_t delta);
  void step_timeout(int32_t delta);
  void post_write();
  void write();
  void on_written(uint32_t edit, const shared::Result<void>& result);
  void set_theme(int32_t index);
  void set_rotation(int32_t index);  // Screen rotation's segment index (display::kScreenRotationsDeg)
  void open_page(std::function<void()> open);
  void keep_scroll();
  // Media player's, Playback control's, Volume control's or Volume level's picker over the Media group; a pick is
  // written (HaSettingsController), the rows follow.
  void open_music_player_picker();
  void open_media_entity_picker(home_assistant::MediaEntityRow row);
  void open_picker(const home_assistant::PickerSpec& spec, std::optional<std::string> selected_id,
                   std::function<void(std::optional<home_assistant::EntityOption>)> on_pick);
  void log_choice(std::string_view line) const;  // never an entity's name
  std::function<void(shared::Result<void>)> make_ha_written();  // a media entity save's answer

  AppPorts ports_;
  HaSettingsController& ha_settings_;
  home_assistant::EntityPickerSource picker_source_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;  // the tab's content on show
  lv_obj_t* column_ = nullptr;   // a group's page column on show
  settings::ui::SettingsGroup group_ = settings::ui::SettingsGroup::top;
  int32_t group_scroll_ = 0;
  std::optional<history::TrainingSettings> draft_;  // shown, not yet on flash
  uint32_t edit_ = 0;    // the draft's number: bumped by every change
  uint32_t sent_ = 0;    // the number being written or written
  uint32_t timer_ = 0;   // the newest posted write; older ones do nothing
  bool has_failed_ = false;
  bool has_ha_failed_ = false;  // the last media entity pick was refused
  int32_t kept_scroll_ = 0;
};

}  // namespace app::ui
