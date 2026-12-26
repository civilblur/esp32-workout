// ScreenSettingsController: see screen_settings_controller.h.
#include "screen_settings_controller.h"

#include <algorithm>
#include <string>
#include <utility>

#include "display/model/display_brightness.h"
#include "display/ui/light_follow_views.h"
#include "home_assistant/ui/entity_picker_page.h"
#include "shared/model/setting.h"

namespace app::ui {

ScreenSettingsController::ScreenSettingsController(const AppPorts& ports, Hooks hooks)
    : ports_(ports), hooks_(std::move(hooks)), picker_source_(ports_.home_assistant) {}

ScreenSettingsController::~ScreenSettingsController() {
  *alive_ = false;
  ports_.screen.on_relative_light_changed = {};
  ports_.screen.on_presence_changed = {};
}

void ScreenSettingsController::open(display::ui::ScreenPage page) {
  switch (page) {
    case display::ui::ScreenPage::brightness: return open_brightness();
    case display::ui::ScreenPage::auto_dim: return open_auto_dim();
    case display::ui::ScreenPage::sleep: return open_sleep();
    case display::ui::ScreenPage::wake_on_presence: return open_wake_on_presence();
  }
}

void ScreenSettingsController::refresh() {
  refresh_light_follow();
  refresh_wake_on_presence();
}

std::function<void()> ScreenSettingsController::post(std::function<void()> then) {
  return [this, alive = std::weak_ptr<bool>(alive_), then = std::move(then)] {
    if (alive.expired()) return;
    ports_.scheduler.post_job([alive, then] {
      if (!alive.expired()) then();
    });
  };
}

// ‹ leaves for SETTINGS from the main loop, not inside the button's own event: the page goes with its screen.
std::function<void()> ScreenSettingsController::make_back() {
  return post([this] {
    if (hooks_.on_close) hooks_.on_close();
  });
}

void ScreenSettingsController::open_brightness() {
  const std::weak_ptr<bool> alive = alive_;
  display::ui::BrightnessView view = display::ui::make_brightness_view(ports_.screen, read_choices());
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
  view.on_light_follow = post([this] { open_light_follow(); });
  brightness_ = display::ui::open_brightness_page(view);
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(brightness_.screen, 0));
}

display::HaChoices ScreenSettingsController::read_choices() const {
  return display::read_ha_choices(shared::SettingsStore{ports_.display_store});
}

void ScreenSettingsController::write_choices(const std::function<void(display::HaChoices&)>& change) {
  // While a page of them shows its choices are the ones in use (a write that failed included), else NVS's.
  const bool is_choices_page = light_follow_.screen != nullptr || wake_on_presence_.screen != nullptr;
  display::HaChoices choices = is_choices_page ? choices_ : read_choices();
  change(choices);
  choices_ = choices;
  shared::SettingsStore settings{ports_.display_store};
  if (!display::write_ha_choices(settings, choices) && ports_.log) {
    ports_.log("screen: Home Assistant choices not saved");
  }
  ports_.screen.set_watched(choices);  // in use until the next start even when not saved
}

void ScreenSettingsController::open_picker(const home_assistant::PickerSpec& spec,
                                           std::optional<std::string> selected_id,
                                           std::function<void(std::optional<home_assistant::EntityOption>)> on_pick) {
  const std::weak_ptr<bool> alive = alive_;
  home_assistant::open_entity_picker(lv_screen_active(),
                                     {.source = picker_source_,
                                      .scheduler = ports_.scheduler,
                                      .open_ha_page =
                                          [this, alive] {
                                            if (!alive.expired() && hooks_.open_home_assistant) {
                                              hooks_.open_home_assistant();
                                            }
                                          }},
                                     spec, std::move(selected_id),
                                     [alive, on_pick = std::move(on_pick)](
                                         std::optional<home_assistant::EntityOption> option) {
                                       if (!alive.expired()) on_pick(std::move(option));
                                     });
}

display::ui::LightFollowView ScreenSettingsController::make_light_follow_view() {
  const std::weak_ptr<bool> alive = alive_;
  const display::HaChoices& choices = choices_;
  display::ui::LightFollowView view = display::ui::make_light_follow_view(ports_.screen, choices, draft_);
  view.on_back = post([this] {
    leave_light_follow();
    open_brightness();
  });
  view.on_light = post([this] {
    // The light chosen now (a pick since the page opened included): the picker marks it.
    std::optional<std::string> light_id;
    if (choices_.light) light_id = std::string(choices_.light->entity_id);
    open_picker(display::ui::make_reference_light_picker_spec(), std::move(light_id),
                [this](std::optional<home_assistant::EntityOption> option) {
                  write_choices([&option](display::HaChoices& choices) { choices.light = std::move(option); });
                  if (ports_.log) {
                    ports_.log(choices_.light ? "screen: reference light set" : "screen: no reference light");
                  }
                  refresh_light_follow();
                });
  });
  // REFERENCE MAX: the level the light would give, then the choice stored.
  view.reference_max.on_slide = [this, alive](int32_t pct) {
    if (alive.expired()) return;
    draft_.reference_max_pct = pct;
    ports_.screen.set_reference_max_preview_pct(pct);
    refresh_light_follow();
  };
  view.reference_max.on_release = [this, alive](int32_t pct) {
    if (alive.expired()) return;
    draft_ = {};
    write_choices([pct](display::HaChoices& choices) { choices.reference_max_pct = pct; });
    refresh_light_follow();
  };
  // SCREEN FLOOR: its own level while it moves; never stored above the ceiling.
  view.floor.on_slide = [this, alive](int32_t slider_pct) {
    if (alive.expired()) return;
    const int32_t floor_pct = display::to_brightness_step_pct(slider_pct);
    draft_.floor_pct = floor_pct;
    ports_.screen.set_level_preview_pct(std::min(floor_pct, ports_.screen.get_brightness_pct()));
    refresh_light_follow();
  };
  view.floor.on_release = [this, alive](int32_t slider_pct) {
    if (alive.expired()) return;
    draft_ = {};
    const int32_t floor_pct =
        std::min(display::to_brightness_step_pct(slider_pct), ports_.screen.get_brightness_pct());
    ports_.screen.write_screen_floor_pct(floor_pct);
    refresh_light_follow();
    if (ports_.log) ports_.log("screen: screen floor " + std::to_string(floor_pct) + "%");
  };
  // SCREEN CEILING: the brightness, as the Brightness page's slider.
  view.ceiling.on_slide = [this, alive](int32_t slider_pct) {
    if (alive.expired()) return;
    const int32_t level_pct = display::to_brightness_step_pct(slider_pct);
    draft_.ceiling_pct = level_pct;
    ports_.screen.set_level_preview_pct(level_pct);
    refresh_light_follow();
  };
  view.ceiling.on_release = [this, alive](int32_t slider_pct) {
    if (alive.expired()) return;
    draft_ = {};
    const int32_t level_pct = display::to_brightness_step_pct(slider_pct);
    ports_.screen.write_brightness_pct(level_pct);
    refresh_light_follow();
    if (ports_.log) ports_.log("screen: brightness " + std::to_string(level_pct) + "%");
  };
  view.on_light_off = [this, alive](bool is_screen_off) {
    if (alive.expired()) return;
    ports_.screen.write_light_off_screen_off(is_screen_off);
    refresh_light_follow();
  };
  return view;
}

void ScreenSettingsController::open_light_follow() {
  draft_ = {};
  choices_ = read_choices();
  light_follow_ = display::ui::open_light_follow_page(make_light_follow_view());
  brightness_ = {};
  // The light's level and Home Assistant's status redraw the page in place.
  ports_.screen.on_relative_light_changed = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) refresh_light_follow();
  };
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(light_follow_.screen, 0));
}

void ScreenSettingsController::refresh_light_follow() {
  if (light_follow_.screen != nullptr) display::ui::update_light_follow_page(light_follow_, make_light_follow_view());
}

void ScreenSettingsController::leave_light_follow() {
  ports_.screen.on_relative_light_changed = {};
  light_follow_ = {};
  draft_ = {};
}

display::ui::WakeOnPresenceView ScreenSettingsController::make_wake_on_presence_view() {
  display::ui::WakeOnPresenceView view = display::ui::make_wake_on_presence_view(ports_.screen, choices_);
  view.on_back = make_back();
  view.on_sensor = post([this] {
    // The sensor chosen now (a pick since the page opened included): the picker marks it.
    std::optional<std::string> sensor_id;
    if (choices_.presence) sensor_id = std::string(choices_.presence->entity_id);
    open_picker(display::ui::make_presence_sensor_picker_spec(), std::move(sensor_id),
                [this](std::optional<home_assistant::EntityOption> option) {
                  write_choices([&option](display::HaChoices& choices) { choices.presence = std::move(option); });
                  refresh_wake_on_presence();
                });
  });
  return view;
}

void ScreenSettingsController::open_wake_on_presence() {
  choices_ = read_choices();
  wake_on_presence_ = display::ui::open_wake_on_presence_page(make_wake_on_presence_view());
  // The sensor's state and Home Assistant's status (as the screen reads them) redraw the page in place.
  ports_.screen.on_presence_changed = [this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) refresh_wake_on_presence();
  };
  if (hooks_.on_page) hooks_.on_page(lv_obj_get_child(wake_on_presence_.screen, 0));
}

void ScreenSettingsController::refresh_wake_on_presence() {
  if (wake_on_presence_.screen != nullptr) {
    display::ui::update_wake_on_presence_page(wake_on_presence_, make_wake_on_presence_view());
  }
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
  view.on_stay_on = [this, alive](bool is_on) {
    if (alive.expired()) return;
    display::DisplaySchedule schedule = ports_.screen.get_schedule();
    schedule.is_on_while_occupied = is_on;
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
