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
//   display.session_kept_on      sleep hours and Screen off after 30 s: a session's 90 s rest keeps the screen lit
//                                at the brightness; its end is one alert wake; ‹ HOME lets go: lit 30 s, then dark
//   display.banner_wakes         a heads-up that comes up by itself at midnight (sleep off): one alert wake
//   display.banner_sleep_hours   the same inside the sleep hours: no alert wake, the screen stays dark
//   display.settings_rows.follows SCREEN with a reference light: Brightness reads Follows light
//   display.brightness.light_follow Home Assistant logged in, no light: the Light follow row, Off
//   display.brightness.follows   a reference light: SCREEN CEILING over the number, the row the light's name
//   display.light_follow         LightFollow.dc.html `following`: LIGHT 35 % → SCREEN 60 % (floor 15, max 70), DAY
//   display.light_follow.above_max  the light at 100 %: 100 → 100, redrawn in place (no new screen)
//   display.light_follow.night_off  the light off at night: Off → Off, NIGHT, no dot
//   display.light_follow.day_off    the light off by day: Off → 100 %
//   display.light_follow.unavailable  the light unavailable: the last values dimmed, the warn line
//   display.light_follow.unreachable  Home Assistant gone: the last values dimmed, Can't reach Home Assistant
//   display.light_follow.on_off  a light that can only be on or off: On → 100 %, no REFERENCE MAX, no chart
//   display.light_follow.on_off_unavailable  the same light unavailable: the warn line under the readout, not over it
//   display.light_follow.no_light  no reference light: None, one line
//   display.light_follow.logged_out  logged out on the page: the row, Log in to Home Assistant first, the level
//   display.light_follow.picker  REFERENCE LIGHT: the picker, lights with their states, None pinned
//   display.light_follow.picked  Hallway switch picked: stored in NVS `display`, watched, the page follows it
//   display.light_follow.slide   REFERENCE MAX moved to 35: the readout and the backlight follow, stored on release
// Walk (tools/sim.sh walk display.wake_overlay): in the sleep hours a tap on About only wakes the screen (no About
// page); the next tap opens it.
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/setup_flow.h"
#include "demo/demo_home_assistant.h"
#include "display/model/display_brightness.h"
#include "display/model/ha_choices.h"
#include "display/service/screen_service.h"
#include "home_assistant/service/ha_service.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "ui_kit/widgets.h"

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
  lv_tick_inc(60'000);  // nobody touched the screen for a minute: past the wake window the sleep hours' start keeps
  get_screen().write_schedule({true, 9 * 60, 10 * 60});
  settle();
  expect(!get_screen().is_backlight_on(), "the screen is lit in the sleep hours");
  expect(get_sim_backlight_pct() == 0, "the backlight is not off");
  lv_refr_now(nullptr);
  expect(is_sim_pixel(240, 240, lv_color_black()), "no black overlay");
}

// A finger's touch as LVGL counts it (the time without a touch starts again), for a tap sent as an event.
void touch() { lv_display_trigger_activity(nullptr); }

// Time goes on by ms with nobody touching the screen: LVGL's tick and the main loop together, a second at a time.
void idle_ms(int64_t ms) {
  for (int64_t done = 0; done < ms; done += 1'000) {
    lv_tick_inc(1'000);
    advance_sim_app(1'000);
  }
  lv_obj_update_layout(lv_screen_active());
}

size_t count_log(std::string_view line) {
  size_t count = 0;
  for (const std::string& logged : get_sim_app_log()) count += logged == line ? 1 : 0;
  return count;
}

constexpr std::string_view kAlertWake = "screen: alert wake";

void open_session_kept_on() {
  start_sim_app({});
  display::ScreenService& screen = get_screen();
  screen.write_brightness_pct(60);
  screen.write_timeout_s(30);
  lv_tick_inc(60'000);  // nobody touched the screen for a minute
  screen.write_schedule({true, 9 * 60, 10 * 60});  // 09:41: the sleep hours
  settle();
  expect(!screen.is_backlight_on(), "HOME is lit in the sleep hours");
  touch();
  screen.start_wake();  // the tap on the wake overlay
  tap_sim_text("Routine B");  // HOME's split bar: the session screen
  settle();
  expect(screen.is_kept_on(), "the session screen does not keep the screen on");
  touch();
  tap_sim_text("Log set 1");
  settle();
  expect_text("Set 2 of 3");
  const size_t alerts = count_log(kAlertWake);
  idle_ms(60'000);  // past Screen off after and the wake window, the rest still running
  expect(screen.is_backlight_on() && get_sim_backlight_pct() == 60, "the screen went dark or dim during the rest");
  expect(count_log(kAlertWake) == alerts, "an alert wake before the rest ran out");
  idle_ms(35'000);  // the 90 s rest has run out
  expect(count_log(kAlertWake) == alerts + 1, "the rest's end was not one alert wake");
  expect(get_sim_backlight_pct() == 60, "the rest's end is not at the brightness");
  idle_ms(10'000);
  expect(count_log(kAlertWake) == alerts + 1, "the rest's end woke the screen more than once");
  touch();
  tap_sim_text("HOME");
  settle();
  expect(!screen.is_kept_on(), "‹ HOME did not let go of the screen");
  expect(screen.is_backlight_on(), "HOME went black under the finger that left the session");
  idle_ms(28'000);
  expect(screen.is_backlight_on(), "HOME went dark inside the wake window");
  idle_ms(3'000);
  expect(!screen.is_backlight_on(), "HOME stayed lit in the sleep hours after the wake window");
}

// A heads-up that comes up by itself at midnight (the last session 1 day ago: none today, Train by tomorrow then).
void open_banner(bool is_in_sleep_hours) {
  start_sim_app({.last_session_days_ago = 1});
  if (is_in_sleep_hours) get_screen().write_schedule({true, 23 * 60, 7 * 60});
  settle();
  expect_no_text("Train by tomorrow");
  const size_t alerts = count_log(kAlertWake);
  // To 00:01, nobody touching the screen: LVGL's idle time first (the jump below moves only the main loop's).
  const auto to_midnight_ms = static_cast<uint32_t>((24 * 60 - (9 * 60 + 41) + 1) * 60'000);
  lv_tick_inc(to_midnight_ms);
  advance_sim_app(to_midnight_ms);
  settle();
  expect_text("Train by tomorrow");
  if (is_in_sleep_hours) {
    expect(count_log(kAlertWake) == alerts, "the banner woke the screen in the sleep hours");
    expect(!get_screen().is_backlight_on(), "the screen is lit in the sleep hours");
  } else {
    expect(count_log(kAlertWake) == alerts + 1, "the banner was not one alert wake");
  }
}

// ---- Light follow ----

home_assistant::EntityOption make_option(std::string_view entity_id, std::string_view name) {
  return {.entity_id = std::pmr::string{entity_id}, .name = std::pmr::string{name}, .state = {}};
}

const display::HaChoices kLivingRoom{.presence = {}, .light = make_option("light.living_room", "Living room lights")};
const display::HaChoices kHallway{.presence = {}, .light = make_option("light.hallway", "Hallway switch")};

AppStart make_ha_start(std::optional<display::HaChoices> choices) {
  return {.ha = {.is_logged_in = true}, .ha_choices = std::move(choices)};
}

// A demo entity's new state, through the socket, and the page after it.
void send_state(std::string_view entity_id, std::string compressed) {
  get_sim_home_assistant()->send_entity_state(entity_id, std::move(compressed));
  advance_sim_app(1'000);
  lv_obj_update_layout(lv_screen_active());
}

// The Brightness page, Home Assistant logged in with these choices; the screen floor at the mockup's 15 %.
void open_brightness_with(const std::optional<display::HaChoices>& choices) {
  open_screen_section(make_ha_start(choices));
  get_screen().write_screen_floor_pct(15);
  tap_sim_text("Brightness");
  settle();
}

void open_light_follow(const std::optional<display::HaChoices>& choices = kLivingRoom) {
  open_brightness_with(choices);
  tap_sim_text("Light follow");
  settle();
  expect_text("Light follow");
  expect_text("Reference light");
}

void open_settings_rows_follows() {
  open_screen_section(make_ha_start(kLivingRoom));
  expect_text("Follows light");
  expect_no_text("100 %");
  check_state("display settings rows follows");
}

void open_brightness_light_follow() {
  open_brightness_with(std::nullopt);
  expect_text("Level");
  expect_text("Light follow");
  expect_text("Off");
  check_state("display brightness light follow");
}

void open_brightness_follows() {
  open_brightness_with(kLivingRoom);
  expect_text("Screen ceiling");
  expect_no_text("Level");
  expect_text("Living room lights");
  expect_no_text("Follows light");
  check_state("display brightness follows");
}

void open_following() {
  open_light_follow();
  expect_text("Living room lights");
  expect_text("Reference max");
  expect_text("70 %");
  expect_text("Screen floor");
  expect_text("15 %");
  expect_text("Screen ceiling");
  expect_text("Screen off when the light is off");
  expect_text("Only at night");
  expect_text("35 %");
  expect_text("60 %");
  expect_text("Day");
  expect_text("Max 70");
  advance_sim_app(display::kFollowFadeMs + 100);  // the floor's change fades in
  expect(get_sim_backlight_pct() == 60, "the backlight does not follow the light (60 %)");
  check_state("display light follow");
}

void open_above_max() {
  open_light_follow();
  const uint32_t screens = ui_kit::count_screens_made();
  send_state("light.living_room", R"({"s":"on","a":{"brightness":255,"supported_color_modes":["brightness"]}})");
  expect(ui_kit::count_screens_made() == screens, "the light's change built a new screen");
  expect_text("100 %");
  expect_no_text("35 %");
  check_state("display light follow above max");
}

void open_night_off() {
  open_light_follow();
  send_state("sun.sun", R"({"s":"below_horizon","a":{}})");
  send_state("light.living_room", R"({"s":"off","a":{"supported_color_modes":["brightness"]}})");
  expect_text("Night");
  expect_no_text("Day");
  expect_no_text("60 %");
  check_state("display light follow night off");
}

void open_day_off() {
  open_light_follow();
  send_state("light.living_room", R"({"s":"off","a":{"supported_color_modes":["brightness"]}})");
  expect_text("Day");
  expect_text("100 %");
  expect_no_text("60 %");
  check_state("display light follow day off");
}

void open_unavailable() {
  open_light_follow();
  send_state("light.living_room", R"({"s":"unavailable","a":{}})");
  expect_text("Light unavailable. The last level is kept.");
  expect_text("35 %");
  expect_text("60 %");
  check_state("display light follow unavailable");
}

void open_unreachable() {
  open_light_follow();
  get_sim_home_assistant()->drop_connection();
  advance_sim_app(2'000);  // the socket closes; the screen reads the status on its tick
  lv_obj_update_layout(lv_screen_active());
  expect_text("Can't reach Home Assistant. The last level is kept.");
  expect_text("35 %");
  expect_text("60 %");
  check_state("display light follow unreachable");
}

void open_on_off() {
  open_light_follow(kHallway);
  expect_text("Hallway switch");
  expect_text("On");
  expect_no_text("Reference max");
  check_state("display light follow on off");
}

void open_on_off_unavailable() {
  open_light_follow(kHallway);
  send_state("light.hallway", R"({"s":"unavailable","a":{}})");
  expect_text("Light unavailable. The last level is kept.");
  expect_text("100 %");
  check_state("display light follow on off unavailable");
}

void open_no_light() {
  open_light_follow(std::nullopt);
  expect_text("None");
  expect_text("Pick a light and the screen dims with it.");
  expect_no_text("Screen floor");
  check_state("display light follow no light");
}

void open_logged_out() {
  open_light_follow();
  (void)get_sim_ha_service()->log_out();
  advance_sim_app(2'000);
  lv_obj_update_layout(lv_screen_active());
  expect_text("Living room lights");
  expect_text("Log in to Home Assistant first");
  expect_text("The screen stays at 100 %.");
  expect_no_text("Screen floor");
  check_state("display light follow logged out");
}

void open_picker() {
  open_light_follow();
  tap_sim_text("Living room lights");
  advance_sim_app(2'000);  // the picker's /api/states
  lv_obj_update_layout(lv_screen_active());
  expect_text("Hallway switch");
  expect_text("None");
}

void open_picked() {
  open_picker();
  tap_sim_text("Hallway switch");
  advance_sim_app(2'000);  // the new watch's first state
  lv_obj_update_layout(lv_screen_active());
  const auto& values = get_sim_stores().display->get_values();
  expect(values.contains("rel_light") && values.at("rel_light") == "light.hallway", "the light is not stored");
  expect_text("Hallway switch");
  expect_text("On");
  expect_no_text("Reference max");
  check_state("display light follow picked");
}

void open_slide() {
  open_light_follow();
  lv_obj_t* slider = find_slider(lv_screen_active());  // the first: REFERENCE MAX
  expect(slider != nullptr, "no slider");
  if (slider == nullptr) return;
  lv_slider_set_value(slider, 35, LV_ANIM_OFF);
  lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);
  settle();
  expect_text("Max 35");
  expect(get_sim_backlight_pct() == 100, "the backlight does not preview the light at the new max");
  expect(get_sim_stores().display->get_values().count("rel_strongest") == 0 ||
             get_sim_stores().display->get_values().at("rel_strongest") != "35",
         "the max was stored before the release");
  lv_obj_send_event(slider, LV_EVENT_RELEASED, nullptr);
  settle();
  expect(get_sim_stores().display->get_values().at("rel_strongest") == "35", "the max is not stored on release");
  check_state("display light follow slide");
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
  add_sim_scenario(scenarios, "display.settings_rows.follows", open_settings_rows_follows);
  add_sim_scenario(scenarios, "display.brightness.light_follow", open_brightness_light_follow);
  add_sim_scenario(scenarios, "display.brightness.follows", open_brightness_follows);
  add_sim_scenario(scenarios, "display.light_follow", open_following);
  add_sim_scenario(scenarios, "display.light_follow.above_max", open_above_max);
  add_sim_scenario(scenarios, "display.light_follow.night_off", open_night_off);
  add_sim_scenario(scenarios, "display.light_follow.day_off", open_day_off);
  add_sim_scenario(scenarios, "display.light_follow.unavailable", open_unavailable);
  add_sim_scenario(scenarios, "display.light_follow.unreachable", open_unreachable);
  add_sim_scenario(scenarios, "display.light_follow.on_off", open_on_off);
  add_sim_scenario(scenarios, "display.light_follow.on_off_unavailable", open_on_off_unavailable);
  add_sim_scenario(scenarios, "display.light_follow.no_light", open_no_light);
  add_sim_scenario(scenarios, "display.light_follow.logged_out", open_logged_out);
  add_sim_scenario(scenarios, "display.light_follow.picker", open_picker);
  add_sim_scenario(scenarios, "display.light_follow.picked", open_picked);
  add_sim_scenario(scenarios, "display.light_follow.slide", open_slide);
  add_sim_scenario(scenarios, "display.sleep", open_sleep);
  add_sim_scenario(scenarios, "display.sleep.off", open_sleep_off);
  add_sim_scenario(scenarios, "display.sleep.clock_not_set", open_sleep_clock_not_set);
  add_sim_scenario(scenarios, "display.dark", open_dark);
  add_sim_scenario(scenarios, "display.session_kept_on", open_session_kept_on);
  add_sim_scenario(scenarios, "display.banner_wakes", [] { open_banner(false); });
  add_sim_scenario(scenarios, "display.banner_sleep_hours", [] { open_banner(true); });
  add_sim_walk(scenarios, "display.wake_overlay", make_wake_walk(), [] {
    open_screen_section();
    lv_obj_t* list = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
    lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
    settle();
    lv_tick_inc(60'000);  // nobody touched the screen for a minute, as in display.dark
    get_screen().write_schedule({true, 9 * 60, 10 * 60});
    settle();
  });
}

}  // namespace sim
