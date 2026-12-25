#pragma once
// SETTINGS' screen pages (internal to the app slice): Brightness, Auto-dim and Sleep. Every change goes to the
// ScreenService at once and is stored there (NVS `display`): no SAVE, as SETTINGS' own rows (the screen shows the
// change as it is made). The brightness slider previews its level while it moves and stores it on release (GLOSSARY
// "Level preview"). It lives from the row's tap until back leaves the page. Runs on the main loop.
#include <cstdint>
#include <functional>
#include <memory>

#include "app/app.h"
#include "display/ui/screen_pages.h"
#include "display/ui/screen_views.h"
#include "lvgl.h"

namespace app::ui {

class ScreenSettingsController {
 public:
  struct Hooks {
    std::function<void(lv_obj_t* status_bar)> on_page;  // a screen of ours was loaded
    std::function<void()> on_close;                     // back to SETTINGS; may free the controller
  };

  ScreenSettingsController(const AppPorts& ports, Hooks hooks);
  ~ScreenSettingsController();
  ScreenSettingsController(const ScreenSettingsController&) = delete;
  ScreenSettingsController& operator=(const ScreenSettingsController&) = delete;

  void open(display::ui::ScreenPage page);

 private:
  void open_brightness();
  void open_auto_dim();
  void open_sleep();
  display::ui::AutoDimView make_auto_dim_view();
  display::ui::SleepView make_sleep_view();
  void refresh_auto_dim();
  void refresh_sleep();
  void write_schedule(const display::DisplaySchedule& schedule);
  std::function<void()> make_back();

  AppPorts ports_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  display::ui::BrightnessPage brightness_;
  display::ui::AutoDimPage auto_dim_;
  display::ui::SleepPage sleep_;
};

}  // namespace app::ui
