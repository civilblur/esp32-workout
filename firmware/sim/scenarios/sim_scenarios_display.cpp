// Settings → SCREEN and its pages (display/ui/screen_pages.h) and the screen's rules in the real app:
//   display.settings_rows        SETTINGS scrolled to SCREEN: Brightness, Auto-dim, Screen off after, Sleep, Theme
//   display.settings_rows.notice after a restart, the stored values; auto-dim's time longer than the screen timeout:
//                                the section says the screen is off first
//   display.brightness           the Brightness page at 75 %
//   display.brightness.slide     the slider moved: the readout and the backlight follow, stored on release
//   display.auto_dim             DIM AFTER 30 s, DIM BY 50 %: fades to 35 %
//   display.auto_dim.never       Never: DIM BY and SLEEP HOURS ONLY dimmed
//   display.auto_dim.off_first   DIM AFTER 10 min, Screen off after 5 min: the warning
//   display.auto_dim.sleep_off   SLEEP HOURS ONLY with the sleep schedule off: the warning
//   display.sleep                the Sleep page, on, 23:00–07:00; the switch turned off and on again
//   display.sleep.off            off: no line under the wheels
//   display.sleep.clock_not_set  on, the clock not set: the schedule waits
//   display.dark                 the sleep hours now (09:00–10:00 at 09:41): the black wake overlay
// Walk (tools/sim.sh walk display.wake_overlay): in the sleep hours a tap on About only wakes the screen (no About
// page); the next tap opens it.
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/setup_flow.h"
#include "display/service/screen_service.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"

namespace sim {
namespace {

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("display: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

display::ScreenService& get_screen() { return *get_sim_screen(); }

void check_state(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// SETTINGS, its list scrolled so SCREEN's header is at the top (the list holds header, rows, notice per section).
void open_screen_section(const AppStart& start = {}) {
  start_sim_app(start);
  tap_sim_text("SETTINGS");
  settle();
  lv_obj_t* list = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
  lv_obj_t* header = lv_obj_get_child(list, 2 * 3);
  lv_obj_scroll_to_y(list, lv_obj_get_y(header) - lv_obj_get_style_pad_top(list, 0), LV_ANIM_OFF);
  settle();
}

void open_page(std::string_view row, const AppStart& start = {}) {
  open_screen_section(start);
  tap_sim_text(row);
  settle();
}

void open_settings_rows() {
  open_screen_section();
  expect_text("Screen");
  expect_text("Brightness");
  expect_text("100 %");
  expect_text("Auto-dim");
  expect_text("Never");
  expect_text("Screen off after");
  expect_text("Never");  // Screen off after's
  expect_text("Sleep");
  expect_text("Off");
  expect_text("Theme");
  check_state("display settings rows");
}

void open_settings_rows_notice() {
  start_sim_app({});
  get_screen().write_timeout_s(30);
  get_screen().write_auto_dim_s(60);
  get_screen().write_brightness_pct(75);
  get_screen().write_schedule({true, 23 * 60, 7 * 60});
  stop_sim_app();
  open_screen_section({.keeps_stores = true});  // as after a restart: read back from NVS `display`
  expect_text("75 %");
  expect_text("60 s");
  expect_text("30 s");
  expect_text("23:00–07:00");
  expect_text("The screen turns off before it would dim.");
  check_state("display settings rows notice");
}

void open_brightness() {
  start_sim_app({});
  get_screen().write_brightness_pct(75);
  stop_sim_app();
  open_page("Brightness", {.keeps_stores = true});
  expect_text("Level");
  expect_text("75 %");
  expect_text("10");
  expect_text("100");
  expect(get_sim_backlight_pct() == 75, "the backlight is not at 75 %");
  check_state("display brightness");
}

lv_obj_t* find_slider(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_slider_class)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_slider(lv_obj_get_child(obj, static_cast<int32_t>(index)))) return found;
  }
  return nullptr;
}

void open_brightness_slide() {
  open_page("Brightness");
  lv_obj_t* slider = find_slider(lv_screen_active());
  expect(slider != nullptr, "no slider");
  if (slider == nullptr) return;
  lv_slider_set_value(slider, 42, LV_ANIM_OFF);
  lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);
  settle();
  expect_text("40 %");
  expect(get_sim_backlight_pct() == 40, "the backlight does not preview 40 %");
  expect(get_screen().get_brightness_pct() == 100, "the level was stored before the release");
  lv_obj_send_event(slider, LV_EVENT_RELEASED, nullptr);
  settle();
  expect(get_sim_stores().display->get_values().at("brightness_pct") == "40", "the level is not stored on release");
  check_state("display brightness slide");
}

void open_auto_dim() {
  start_sim_app({});
  get_screen().write_brightness_pct(75);
  get_screen().write_auto_dim_s(30);
  get_screen().write_dim_by_pct(50);
  stop_sim_app();
  open_page("Auto-dim", {.keeps_stores = true});
  expect_text("Dim after");
  expect_text("30 s");
  expect_text("Dim by");
  expect_text("50 %");
  expect_text("Sleep hours only");
  expect_text("Fades to 35 % over a minute.");
  check_state("display auto-dim");
}

void open_auto_dim_never() {
  open_page("Auto-dim");
  expect_text("Never");
  expect_text("Lowest");
  expect_text("The screen never dims.");
  check_state("display auto-dim never");
}

void open_auto_dim_off_first() {
  start_sim_app({});
  get_screen().write_auto_dim_s(10 * 60);
  get_screen().write_timeout_s(5 * 60);
  stop_sim_app();
  open_page("Auto-dim", {.keeps_stores = true});
  expect_text("10 min");
  expect_text("The screen turns off before it would dim.");
  check_state("display auto-dim off first");
}

void open_auto_dim_sleep_off() {
  start_sim_app({});
  get_screen().write_auto_dim_s(30);
  stop_sim_app();
  open_page("Auto-dim", {.keeps_stores = true});
  tap_sim_text("Sleep hours only");
  settle();
  expect(get_screen().is_dim_in_sleep_hours_only(), "SLEEP HOURS ONLY did not turn on");
  expect_text("Sleep is off, so the screen never dims.");
  check_state("display auto-dim sleep off");
}

void open_sleep() {
  start_sim_app({});
  get_screen().write_schedule({true, 23 * 60, 7 * 60});
  stop_sim_app();
  open_page("Sleep", {.keeps_stores = true});
  expect_text("Sleep schedule");
  expect_text("Off from");
  expect_text("To");
  expect_text("A tap lights the screen for 30 s.");
  tap_sim_text("Sleep schedule");
  settle();
  expect(!get_screen().get_schedule().is_enabled, "the switch did not turn the schedule off");
  expect_no_text("A tap lights the screen for 30 s.");
  tap_sim_text("Sleep schedule");
  settle();
  expect(get_screen().get_schedule().is_enabled, "the switch did not turn the schedule on");
  expect(get_sim_stores().display->get_values().at("enabled") == "1", "the schedule is not stored");
  check_state("display sleep");
}

void open_sleep_off() {
  open_page("Sleep");
  expect_text("Sleep schedule");
  expect_no_text("A tap lights the screen for 30 s.");
  check_state("display sleep off");
}

void open_sleep_clock_not_set() {
  start_sim_app({.has_wifi = false, .is_clock_set = false});
  advance_sim_app(app::kJoinTimeoutMs);  // the saved network's join timeout, then HOME
  get_screen().write_schedule({true, 23 * 60, 7 * 60});
  tap_sim_text("SETTINGS");
  settle();
  lv_obj_t* list = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
  lv_obj_scroll_to_y(list, lv_obj_get_y(lv_obj_get_child(list, 2 * 3)) - lv_obj_get_style_pad_top(list, 0),
                     LV_ANIM_OFF);
  settle();
  tap_sim_text("Sleep");
  settle();
  expect_text("The schedule starts once the clock is set.");
  check_state("display sleep clock not set");
}

// The sleep hours now: dark, the overlay over the page.
void open_dark() {
  open_screen_section();
  get_screen().write_schedule({true, 9 * 60, 10 * 60});
  settle();
  expect(!get_screen().is_backlight_on(), "the screen is lit in the sleep hours");
  expect(get_sim_backlight_pct() == 0, "the backlight is not off");
  lv_refr_now(nullptr);
  expect(is_sim_pixel(240, 240, lv_color_black()), "no black overlay");
}

std::vector<SimStep> make_wake_walk() {
  return {
      {.tap_text = "About",
       .run =
           [] {
             if (get_screen().is_backlight_on() && !is_shown("SIBYL SYSTEM OS")) return;
             set_sim_scenario_failed("display: the tap on the dark screen did not only wake it");
           },
       .wait_ms = 400,
       .expect_no_text = "SIBYL SYSTEM OS",
       .shot = "build/sim-walks/display.wake_overlay/01-woken.png"},
      {.tap_text = "About",
       .wait_ms = 600,
       .expect_text = "SIBYL SYSTEM OS",
       .shot = "build/sim-walks/display.wake_overlay/02-about.png"},
  };
}

}  // namespace

void add_sim_scenarios_display(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "display.settings_rows", open_settings_rows);
  add_sim_scenario(scenarios, "display.settings_rows.notice", open_settings_rows_notice);
  add_sim_scenario(scenarios, "display.brightness", open_brightness);
  add_sim_scenario(scenarios, "display.brightness.slide", open_brightness_slide);
  add_sim_scenario(scenarios, "display.auto_dim", open_auto_dim);
  add_sim_scenario(scenarios, "display.auto_dim.never", open_auto_dim_never);
  add_sim_scenario(scenarios, "display.auto_dim.off_first", open_auto_dim_off_first);
  add_sim_scenario(scenarios, "display.auto_dim.sleep_off", open_auto_dim_sleep_off);
  add_sim_scenario(scenarios, "display.sleep", open_sleep);
  add_sim_scenario(scenarios, "display.sleep.off", open_sleep_off);
  add_sim_scenario(scenarios, "display.sleep.clock_not_set", open_sleep_clock_not_set);
  add_sim_scenario(scenarios, "display.dark", open_dark);
  add_sim_walk(scenarios, "display.wake_overlay", make_wake_walk(), [] {
    open_screen_section();
    lv_obj_t* list = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
    lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
    settle();
    get_screen().write_schedule({true, 9 * 60, 10 * 60});
    settle();
  });
}

}  // namespace sim
