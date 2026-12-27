#pragma once
// The SETTINGS tab (internal to the app slice): builds the view from the training store, the network and the device's
// own settings, and writes what is changed. It lives as long as the frame, so a write still waiting survives a change
// of tab. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "display/ui/screen_views.h"
#include "history/model/training_settings.h"
#include "lvgl.h"
#include "settings/ui/settings_view.h"

namespace app::ui {

class SettingsController {
 public:
  struct Hooks {
    std::function<void()> rebuild;     // the tab's screen again (another theme)
    std::function<void()> open_about;  // the About page takes the tab's place
    std::function<void()> open_plates = {};    // so does Weight plates
    std::function<void()> open_handles = {};  // and Handles
    std::function<void()> open_wifi = {};     // and Wi-Fi
    std::function<void()> open_server = {};   // and Server
    std::function<void()> open_home_assistant = {};  // and Home Assistant
    // Brightness, Auto-dim, Sleep or Presence sensor.
    std::function<void(display::ui::ScreenPage)> open_screen_page = {};
  };

  // ha_settings: the Home Assistant settings the SCREEN rows show (the presence sensor); AppController's, which
  // outlives this.
  SettingsController(const AppPorts& ports, const HaSettingsController& ha_settings, Hooks hooks);
  ~SettingsController();
  SettingsController(const SettingsController&) = delete;
  SettingsController& operator=(const SettingsController&) = delete;

  // SETTINGS' content area on show (empty), or nullptr for another tab or screen: an unwritten change is written then.
  void show(lv_obj_t* content);
  void refresh();  // the view in place
  // Puts the list back where it was when it was last left for a rebuild or another page.
  void restore_scroll();

 private:
  settings::ui::SettingsView make_view();
  history::TrainingSettings get_values() const;
  void step(settings::SettingKey key, int32_t delta);
  void step_timeout(int32_t delta);
  void post_write();
  void write();
  void on_written(uint32_t edit, const shared::Result<void>& result);
  void set_theme(int32_t index);
  void open_page(std::function<void()> open);
  void keep_scroll();

  AppPorts ports_;
  const HaSettingsController& ha_settings_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  lv_obj_t* content_ = nullptr;
  std::optional<history::TrainingSettings> draft_;  // shown, not yet on flash
  uint32_t edit_ = 0;    // the draft's number: bumped by every change
  uint32_t sent_ = 0;    // the number being written or written
  uint32_t timer_ = 0;   // the newest posted write; older ones do nothing
  bool has_failed_ = false;
  int32_t kept_scroll_ = 0;
};

}  // namespace app::ui
