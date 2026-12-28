#pragma once
// SETTINGS' screen pages (internal to the app slice): Brightness, Auto-dim, Sleep and Presence sensor, and the light
// follow page behind Brightness. Every change goes to the ScreenService at once and is stored there (NVS `display`): no
// SAVE, as SETTINGS' own rows (the screen shows the change as it is made). A slider previews its level while it moves
// and stores it on release (GLOSSARY "Level preview"). The Home Assistant choices (presence sensor, reference light,
// reference max) are read from and written to the `ha_settings` record through HaSettingsController, which hands them
// to ScreenService::set_watched (write_choices); an entity is chosen in the entity picker over the page on show
// (open_picker). It lives from the row's tap until back leaves for SETTINGS (or the picker's LOG IN). Runs on the main
// loop.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/app.h"
#include "app/service/ha_settings_controller.h"
#include "display/model/ha_choices.h"
#include "display/ui/light_follow_page.h"
#include "display/ui/presence_views.h"
#include "display/ui/screen_pages.h"
#include "display/ui/screen_views.h"
#include "display/ui/presence_sensor_page.h"
#include "home_assistant/service/entity_picker_source.h"
#include "lvgl.h"

namespace app::ui {

class ScreenSettingsController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
    std::function<void()> open_home_assistant;          // the picker's LOG IN; may free the controller
  };

  // ha_settings: AppController's, which outlives this.
  ScreenSettingsController(const AppPorts& ports, HaSettingsController& ha_settings, Hooks hooks);
  ~ScreenSettingsController();
  ScreenSettingsController(const ScreenSettingsController&) = delete;
  ScreenSettingsController& operator=(const ScreenSettingsController&) = delete;

  void open(display::ui::ScreenPage page);
  void refresh();  // Home Assistant's status changed: the light follow or Presence sensor page, if it shows
  // The store changed (a pulled ha_settings among others): the choices read again, then refresh.
  void refresh_choices();

 private:
  void open_brightness();
  void open_auto_dim();
  void open_sleep();
  void open_light_follow();
  void open_presence_sensor();
  display::ui::AutoDimView make_auto_dim_view();
  display::ui::SleepView make_sleep_view();
  display::ui::LightFollowView make_light_follow_view();
  display::ui::PresenceSensorView make_presence_sensor_view();
  void refresh_auto_dim();
  void refresh_sleep();
  void refresh_light_follow();
  void refresh_presence_sensor();
  void write_schedule(const display::DisplaySchedule& schedule);
  // The Home Assistant choices in use (a change not saved yet included), and a change of them: in use at once, saved
  // in the record; a page of them shows the record's again if the save fails.
  display::HaChoices read_choices() const;
  void write_choices(const std::function<void(display::HaChoices&)>& change);
  // The entity picker over the page on show; on_pick gets the chosen entity (nullopt: the pinned None). LOG IN closes
  // it and opens the Home Assistant page.
  void open_picker(const home_assistant::PickerSpec& spec, std::optional<std::string> selected_id,
                   std::function<void(std::optional<home_assistant::EntityOption>)> on_pick);
  // open_picker with the choice in `member` now (a pick since the page opened included) marked; a pick stores it
  // (write_choices), then `then` runs.
  void pick_choice(const home_assistant::PickerSpec& spec,
                   std::optional<home_assistant::EntityOption> display::HaChoices::* member, std::function<void()> then);
  std::function<void()> make_back();
  std::function<void()> post(std::function<void()> then);  // from the main loop, never inside a tap's own event
  void leave_light_follow();

  AppPorts ports_;
  HaSettingsController& ha_settings_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  home_assistant::EntityPickerSource picker_source_;
  display::ui::BrightnessPage brightness_;
  display::ui::AutoDimPage auto_dim_;
  display::ui::SleepPage sleep_;
  display::ui::LightFollowPage light_follow_;
  display::ui::PresenceSensorPage presence_sensor_;
  display::ui::LightFollowDraft draft_;  // the light follow slider that moves now
  display::HaChoices choices_;  // as last read, while the light follow or Presence sensor page shows
};

}  // namespace app::ui
