// SETTINGS (settings/ui/settings_page.h) in the real app on the demo journal:
//   settings                 the list's top: rows at x 20, values at the right, the thumb
//   settings.bottom          scrolled to SYSTEM
//   settings.theme_persists  the other theme at once, after a restart, and back
//   settings.about           the About page, and back to the list where it was
//   settings.target          three taps on + write one record; HOME reads it
//   settings.target_full      a full journal: the row goes back and the section says so
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/memory_journal_files.h"
#include "history/model/training_settings.h"
#include "history/service/training_store.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "ui_kit/tokens.h"
#include "ui_kit/version_text.h"

namespace sim {
namespace {

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("settings: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

lv_obj_t* get_content() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_list() { return lv_obj_get_child(get_content(), 0); }
// The list holds, per section: its header, its rows' block and its notice.
lv_obj_t* get_row(int32_t section, int32_t row) {
  return lv_obj_get_child(lv_obj_get_child(get_list(), section * 3 + 1), row);
}
// A row's control: in the value box after the title.
lv_obj_t* get_control(int32_t section, int32_t row) {
  return lv_obj_get_child(lv_obj_get_child(get_row(section, row), 1), 0);
}

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

bool is_pixel(int32_t x, int32_t y, lv_color_t want) {
  const auto pixel = read_sim_pixel(x, y);
  return pixel && lv_color_to_u16(lv_color_hex(*pixel)) == lv_color_to_u16(want);
}

void check_state(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

void open_tab(const AppStart& start) {
  start_sim_app(start);
  tap_sim_text("SETTINGS");
  settle();
}

void scroll_to_bottom() {
  lv_obj_scroll_to_y(get_list(), lv_obj_get_scroll_y(get_list()) + lv_obj_get_scroll_bottom(get_list()), LV_ANIM_OFF);
  settle();
}

void tap_step(int32_t row, int32_t button) {
  lv_obj_send_event(lv_obj_get_child(get_control(0, row), button), LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
}

size_t count_settings_records() {
  const std::string month = get_sim_stores().journal->read_file("2026-12.jl").value_or("");
  size_t count = 0;
  for (size_t at = month.find(R"("kind":"settings")"); at != std::string::npos;
       at = month.find(R"("kind":"settings")", at + 1)) {
    ++count;
  }
  return count;
}

void open_list() {
  open_tab({});
  expect_text("Training");
  expect_text("Weekly target");
  expect_text("2 days");
  expect_text("3 days");
  expect_text("1 day");
  expect_text("12 chips");
  expect_text("2 handles");
  check_tab_layout("settings layout");
  check_state("settings");
  expect(get_area(get_row(0, 0)).x1 == 20, "the rows do not start at x 20");
  expect(get_area(get_row(0, 0)).x2 == 459, "the rows do not end at x 459");
  // The chevron row's right end, and one column of stepper buttons.
  expect(get_area(lv_obj_get_child(get_row(1, 0), -1)).x2 == 459, "a link's chevron does not end at x 459");
  for (const int32_t button : {0, 2}) {
    const lv_area_t first = get_area(lv_obj_get_child(get_control(0, 0), button));
    for (const int32_t row : {1, 2}) {
      const lv_area_t other = get_area(lv_obj_get_child(get_control(0, row), button));
      expect(first.x1 == other.x1 && first.x2 == other.x2, "the steppers' buttons don't line up");
    }
  }
  const lv_area_t list = get_area(get_list());
  lv_refr_now(nullptr);
  expect(is_pixel(470, list.y1 + 20, ui_kit::kColorOff), "no thumb at x 470");
}

void open_bottom() {
  open_tab({});
  scroll_to_bottom();
  expect_text("System");
  expect_text("V" + ui_kit::get_version_text());
  expect_text("Hemma");
  expect_text("Dark");
  check_state("settings bottom");
}

// The Theme row into view.
void show_theme_row() {
  lv_obj_scroll_to_y(get_list(), 0, LV_ANIM_OFF);
  settle();
  lv_obj_scroll_to_view_recursive(get_row(2, 0), LV_ANIM_OFF);
  settle();
}

void open_theme_persists() {
  const bool is_run_light = ui_kit::get_appearance() == ui_kit::Appearance::light;
  const lv_color_t own = lv_color_hex(is_run_light ? 0xFFFFFF : 0x0B1016);
  const lv_color_t other = lv_color_hex(is_run_light ? 0x0B1016 : 0xFFFFFF);
  const char* other_word = is_run_light ? "Dark" : "Light";
  const char* own_word = is_run_light ? "Light" : "Dark";

  open_tab({});
  show_theme_row();
  expect(is_pixel(240, 200, own), "(240, 200) is not the run's background");
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  tap_sim_text(other_word);
  settle();
  expect(is_pixel(240, 200, other), "(240, 200) is not the other background");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "the list moved with the theme");

  stop_sim_app();
  start_sim_app({.stops_at_boot_screen = true, .keeps_stores = true});
  settle();
  expect(is_pixel(240, 200, other), "the boot screen is not in the chosen theme");

  stop_sim_app();
  open_tab({.keeps_stores = true});
  show_theme_row();
  expect(is_pixel(240, 200, other), "the theme did not survive the restart");
  check_state("settings other theme");
  tap_sim_text(own_word);
  settle();
  expect(is_pixel(240, 200, own), "(240, 200) is not the run's background again");
}

void open_about() {
  open_tab({});
  scroll_to_bottom();
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  tap_sim_text("About");
  settle();
  expect_text("SIBYL SYSTEM OS");
  expect_text("V" + ui_kit::get_version_text());
  expect_text("09:41");
  check_state("about");
  // Back: the header's first child, to the list where it was; then in again for the screenshot.
  lv_obj_t* header = lv_obj_get_child(lv_screen_active(), 1);
  lv_obj_send_event(lv_obj_get_child(header, 0), LV_EVENT_CLICKED, nullptr);
  settle();
  expect_text("Weight chips");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "back did not return to the same place");
  tap_sim_text("About");
  settle();
}

void open_target() {
  open_tab({});
  const size_t before = count_settings_records();
  for (int32_t tap = 0; tap < 3; ++tap) {
    tap_step(0, 2);
    advance_sim_app(300);
  }
  expect_text("5 days");
  expect(count_settings_records() == before, "a record was written before the taps went quiet");
  advance_sim_app(1'500);
  settle();
  expect(count_settings_records() == before + 1, "not one new settings record");
  const history::TrainingSettings& stored = get_sim_training()->get_state().settings;
  expect(stored.weekly_target == 5, "the stored target is not 5");
  expect(stored.id == history::make_seed_settings().id, "the record has another id than the seed's");
  // Leaving the tab writes at once.
  tap_step(0, 0);
  tap_sim_text("HOME");
  settle();
  expect(get_sim_training()->get_state().settings.weekly_target == 4, "leaving the tab did not write");
  tap_sim_text("SETTINGS");
  settle();
  tap_step(0, 2);
  advance_sim_app(1'600);
  tap_sim_text("HOME");
  settle();
  expect_text("1 / 5");  // this week of the new target
  tap_sim_text("SETTINGS");
  settle();
  expect_text("5 days");
}

void open_target_full() {
  open_tab({.is_journal_full = true});
  tap_step(0, 2);
  expect_text("3 days");
  expect_no_text("Not saved. Try again");
  advance_sim_app(1'600);
  settle();
  expect_text("2 days");
  expect_text("Not saved. Try again");
  check_state("settings full");
  // The next tap takes the line away.
  tap_step(1, 2);
  expect_no_text("Not saved. Try again");
  advance_sim_app(1'600);
  settle();
  expect_text("Not saved. Try again");
}

}  // namespace

void add_sim_scenarios_settings(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings", open_list);
  add_sim_scenario(scenarios, "settings.bottom", open_bottom);
  add_sim_scenario(scenarios, "settings.theme_persists", open_theme_persists);
  add_sim_scenario(scenarios, "settings.about", open_about);
  add_sim_scenario(scenarios, "settings.target", open_target);
  add_sim_scenario(scenarios, "settings.target_full", open_target_full);
}

}  // namespace sim
