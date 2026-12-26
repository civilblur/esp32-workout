// ScreenSettingsController: see screen_settings_controller.h.
#include "screen_settings_controller.h"

#include <string>
#include <utility>

#include "display/model/display_brightness.h"

namespace app::ui {

ScreenSettingsController::ScreenSettingsController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), hooks_(std::move(hooks)) {}

ScreenSettingsController::~ScreenSettingsController() { *alive_ = false; }

void ScreenSettingsController::open(display::ui::ScreenPage page) {
  switch (page) {
    case display::ui::ScreenPage::brightness: return open_brightness();
    case display::ui::ScreenPage::auto_dim: return open_auto_dim();
    case display::ui::ScreenPage::sleep: return open_sleep();
  }
}

// ‹ leaves for SETTINGS from the main loop, not inside the button's own event: the page goes with its screen.
std::function<void()> ScreenSettingsController::make_back() {
  return [this, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    ports_.scheduler.post_job([this, alive] {
      if (!alive.expired() && hooks_.on_close) hooks_.on_close();
    });
  };
}

void ScreenSettingsController::open_brightness() {
  const std::weak_ptr<bool> alive = alive_;
  display::ui::BrightnessView view = display::ui::make_brightness_view(ports_.screen);
  view.on_back = make_back();
  const std::string unit = view.unit;
  view.on_slide = [this, alive, unit](int32_t slider_pct) {
    if (alive.expired()) return;
    const int32_t level_pct = display::to_brightness_step_pct(slider_pct);
    ports_.screen.set_level_preview_pct(level_pct);
    display::ui::update_brightness_readout(brightness_, display::ui::make_level_text(level_pct), unit);
  };
  view.on_release = [this, alive, unit](int32_t slider_pct) {
    if (alive.expired()) return;
    const int32_t level_pct = display::to_brightness_step_pct(slider_pct);
    ports_.screen.write_brightness_pct(level_pct);
    display::ui::update_brightness_readout(brightness_, display::ui::make_level_text(level_pct), unit);
    if (ports_.log) ports_.log("screen: brightness " + std::to_string(level_pct) + "%");
  };
  brightness_ = display::ui::open_brightness_page(view);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(brightness_.screen, 0));
}

display::ui::AutoDimView ScreenSettingsController::make_auto_dim_view() {
  const std::weak_ptr<bool> alive = alive_;
  display::ui::AutoDimView view = display::ui::make_auto_dim_view(ports_.screen);
  view.on_back = make_back();
  const auto step_after = [this, alive](int32_t delta) {
    return [this, alive, delta] {
      if (alive.expired()) return;
      ports_.screen.write_auto_dim_s(display::step_auto_dim_s(ports_.screen.get_auto_dim_s(), delta));
      refresh_auto_dim();
    };
  };
  const auto step_by = [this, alive](int32_t delta) {
    return [this, alive, delta] {
      if (alive.expired()) return;
      ports_.screen.write_dim_by_pct(display::step_dim_by_pct(ports_.screen.get_dim_by_pct(), delta));
      refresh_auto_dim();
    };
  };
  view.after.on_less = step_after(-1);
  view.after.on_more = step_after(1);
  view.by.on_less = step_by(-1);
  view.by.on_more = step_by(1);
  view.on_sleep_hours_only = [this, alive](bool is_on) {
    if (alive.expired()) return;
    ports_.screen.write_dim_in_sleep_hours_only(is_on);
    refresh_auto_dim();
  };
  return view;
}

void ScreenSettingsController::open_auto_dim() {
  auto_dim_ = display::ui::open_auto_dim_page(make_auto_dim_view());
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(auto_dim_.screen, 0));
}

void ScreenSettingsController::refresh_auto_dim() {
  if (auto_dim_.screen != nullptr) display::ui::update_auto_dim_page(auto_dim_, make_auto_dim_view());
}

display::ui::SleepView ScreenSettingsController::make_sleep_view() {
  const std::weak_ptr<bool> alive = alive_;
  display::ui::SleepView view = display::ui::make_sleep_view(ports_.screen);
  view.on_back = make_back();
  view.on_switch = [this, alive](bool is_on) {
    if (alive.expired()) return;
    display::DisplaySchedule schedule = ports_.screen.get_schedule();
    schedule.is_enabled = is_on;
    write_schedule(schedule);
  };
  view.on_off_minute = [this, alive](int32_t minute) {
    if (alive.expired()) return;
    display::DisplaySchedule schedule = ports_.screen.get_schedule();
    schedule.off_minute = static_cast<uint16_t>(minute);
    write_schedule(schedule);
  };
  view.on_on_minute = [this, alive](int32_t minute) {
    if (alive.expired()) return;
    display::DisplaySchedule schedule = ports_.screen.get_schedule();
    schedule.on_minute = static_cast<uint16_t>(minute);
    write_schedule(schedule);
  };
  return view;
}

void ScreenSettingsController::open_sleep() {
  sleep_ = display::ui::open_sleep_page(make_sleep_view());
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(sleep_.screen, 0));
}

// The page stays lit while it is used: a schedule that puts now into the sleep hours opens the wake window first (each
// touch while lit then restarts it), so the screen never goes black under the finger that set it.
void ScreenSettingsController::write_schedule(const display::DisplaySchedule& schedule) {
  if (display::has_sleep_hours(schedule) && !ports_.screen.is_sleep_hours()) ports_.screen.start_wake();
  ports_.screen.write_schedule(schedule);
  refresh_sleep();
}

void ScreenSettingsController::refresh_sleep() {
  if (sleep_.screen != nullptr) display::ui::update_sleep_page(sleep_, make_sleep_view());
}

}  // namespace app::ui
