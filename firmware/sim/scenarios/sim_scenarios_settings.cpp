// SETTINGS (settings/ui/settings_page.h) in the real app on the demo journal:
//   settings                 the list's top: rows at x 20, values at the right, the thumb
//   settings.bottom          scrolled to SYSTEM
//   settings.theme_persists  the other theme at once, after a restart, and back
//   settings.about           the About page, and back to the list where it was
//   settings.target          three taps on + write one record; HOME reads it
//   settings.target_full      a full journal: the row goes back and the section says so
//   settings.chips            Weight chips: a row per chip, the steppers on one column
//   settings.chips.add        ADD CHIP's layer; 1.25 kg becomes a row; SAVE writes one record
//   settings.chips.discard    back after a change asks: CANCEL keeps it, DISCARD writes nothing
//   settings.chips.full       a full journal: the page and its change stay, and it says so
//   settings.handles          Handles: the default tagged
//   settings.handle           a new handle: the name page first, DONE, SAVE
//   settings.handle.edit      the default: another one, DELETE HANDLE asks and deletes
#include <algorithm>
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
#include "sim_walk_steps.h"
#include "ui_kit/tokens.h"
#include "ui_kit/version_text.h"
#include "ui_kit/widgets.h"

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

size_t count_records(const std::string& kind) {
  const std::string month = get_sim_stores().journal->read_file("2026-12.jl").value_or("");
  const std::string wanted = R"("kind":")" + kind + '"';
  size_t count = 0;
  for (size_t at = month.find(wanted); at != std::string::npos; at = month.find(wanted, at + 1)) ++count;
  return count;
}

size_t count_settings_records() { return count_records("settings"); }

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

// ---- The equipment pages ----

// A page: the status bar, the header, the column (its notice, then the list and the button).
lv_obj_t* get_header() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_column() { return lv_obj_get_child(lv_screen_active(), 2); }
lv_obj_t* get_page_row(int32_t row) { return lv_obj_get_child(lv_obj_get_child(get_column(), 1), row); }
// A stepper row's button: - (0) or + (2).
lv_obj_t* get_step_button(int32_t row, int32_t button) {
  return lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(get_page_row(row), 1), 0), button);
}

void tap_page_step(int32_t row, int32_t button) {
  lv_obj_send_event(get_step_button(row, button), LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
}

void tap(std::string_view text) {
  tap_sim_text(text);
  settle();
}

void tap_back() {
  lv_obj_send_event(lv_obj_get_child(get_header(), 0), LV_EVENT_CLICKED, nullptr);
  settle();
}

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// The header's last child is the SAVE group: its words, then the button.
bool is_save_enabled() {
  lv_obj_t* group = lv_obj_get_child(get_header(), -1);
  return lv_obj_has_flag(lv_obj_get_child(group, 1), LV_OBJ_FLAG_CLICKABLE);
}

void open_equipment(std::string_view row, const AppStart& start = {}) {
  open_tab(start);
  tap(row);
}

int32_t get_chip_count(int32_t weight_g) {
  int32_t count = 0;
  for (const session::WeightChip& chip : get_sim_training()->get_state().chips) {
    if (chip.weight_g == weight_g && !chip.is_hidden) count += chip.count;
  }
  return count;
}

void open_chips() {
  open_equipment("Weight chips");
  expect_text("Weight chips");
  expect_text("2.5 kg");
  expect_text("0.5 kg");
  expect_text("Add chip");
  expect_text("09:41");
  expect_no_text("Unsaved changes");
  expect(!is_save_enabled(), "SAVE is ready with nothing changed");
  for (const int32_t button : {0, 2}) {
    const lv_area_t first = get_area(get_step_button(0, button));
    const lv_area_t second = get_area(get_step_button(1, button));
    expect(first.x1 == second.x1 && first.x2 == second.x2, "the steppers' buttons don't line up");
  }
  check_page("settings chips");
}

void open_chips_add() {
  open_equipment("Weight chips");
  const size_t before = count_records("weight_chip");
  tap("Add chip");
  expect_text("1.25 kg");
  check_page("settings chips layer");
  tap("Add");
  expect_text("1.25 kg");
  expect_text("Unsaved changes");
  expect(is_save_enabled(), "SAVE is not ready after a new chip");
  expect(count_records("weight_chip") == before, "a chip was written before SAVE");
  check_page("settings chips unsaved");
  tap("Save");
  expect(count_records("weight_chip") == before + 1, "SAVE did not write one record");
  expect(get_chip_count(1250) == 1, "the new chip is not stored");
  expect_text("1.25 kg");
  expect_no_text("Unsaved changes");
  // Count 0 and SAVE: hidden, and the row goes; adding the weight brings the same record back.
  tap_page_step(1, 0);
  tap("Save");
  expect_no_text("1.25 kg");
  expect(get_chip_count(1250) == 0, "a chip at count 0 is still shown");
  const size_t chips = get_sim_training()->get_state().chips.size();
  tap("Add chip");
  tap("Add");
  tap("Save");
  expect(get_sim_training()->get_state().chips.size() == chips, "the weight got a second record");
  expect(get_chip_count(1250) == 1, "the chip did not come back");
  tap_back();
  expect_text("13 chips");
}

void open_chips_discard() {
  open_equipment("Weight chips");
  const size_t before = count_records("weight_chip");
  tap_page_step(0, 2);
  expect_text("5");
  expect_text("Unsaved changes");
  tap_back();
  expect_text("Discard changes?");
  check_page("settings chips discard");
  tap("Cancel");
  expect_text("5");
  expect_text("Unsaved changes");
  tap_back();
  tap("Discard");
  expect_text("Weekly target");
  expect_text("12 chips");
  expect(count_records("weight_chip") == before, "a discarded change was written");
  // And again, for the screenshot.
  tap("Weight chips");
  tap_page_step(0, 2);
  tap_back();
}

void open_chips_full() {
  open_equipment("Weight chips", {.is_journal_full = true});
  tap_page_step(0, 2);
  expect_no_text("Not saved. Try again");
  tap("Save");
  expect_text("Not saved. Try again");
  expect_text("5");
  expect_text("Unsaved changes");
  check_page("settings chips full");
}

void open_handles() {
  open_equipment("Handles");
  expect_text("Handles");
  expect_text("Dumbbell handle");
  expect_text("1.25 kg · 2");
  expect_text("Default");
  expect_text("Add handle");
  check_page("settings handles");
}

lv_obj_t* find_keyboard() {
  lv_obj_t* screen = lv_screen_active();
  for (uint32_t index = 0; index < lv_obj_get_child_count(screen); ++index) {
    lv_obj_t* child = lv_obj_get_child(screen, static_cast<int32_t>(index));
    if (lv_obj_check_type(child, &lv_buttonmatrix_class)) return child;
  }
  return nullptr;
}

bool type_and_finish(const std::string& letters) {
  WalkSteps steps("settings.handle", copy::Language::en);
  steps.type(letters);
  steps.tap_key("Done");
  if (!run_sim_walk(steps.take())) return false;
  settle();
  return true;
}

void open_handle() {
  open_equipment("Handles");
  const size_t before = count_records("handle");
  tap("Add handle");
  lv_obj_t* keyboard = find_keyboard();
  if (keyboard == nullptr) return expect(false, "no keyboard: the name page does not come first");
  expect(!ui_kit::is_return_key_enabled(keyboard), "DONE is ready with no name");
  check_page("settings handle name");
  if (!type_and_finish("travel")) return;
  expect_text("New handle");
  expect_text("travel");
  expect_text("1.25 kg");
  expect_no_text("Delete handle");
  expect_text("Unsaved changes");
  // The name page twice more: DONE, then back (the keyboard closes with its page).
  for (int32_t round = 0; round < 2; ++round) {
    tap("Name");
    if (!type_and_finish("s")) return;
    tap("Name");
    tap_back();
  }
  expect_text("travelss");
  tap_page_step(1, 2);
  expect_text("1.5 kg");
  expect(count_records("handle") == before, "a handle was written before SAVE");
  check_page("settings handle new");
  tap("Save");
  expect(count_records("handle") == before + 1, "SAVE did not write one record");
  expect_text("Delete handle");
  expect_no_text("Unsaved changes");
}

// The layer and the name page on their own, for the screenshots.
void open_chips_layer() {
  open_equipment("Weight chips");
  tap("Add chip");
  expect_text("1.25 kg");
  check_page("settings chips layer shot");
}

void open_handle_name() {
  open_equipment("Handles");
  tap("Add handle");
  expect_text("Name");
  expect_text("09:41");
}

void open_handle_new() {
  open_handle_name();
  if (!type_and_finish("travel")) return;
  check_page("settings handle unsaved");
}

int32_t count_shown_handles() {
  const auto& handles = get_sim_training()->get_state().handles;
  return static_cast<int32_t>(std::ranges::count(handles, false, &session::Handle::is_hidden));
}

std::string get_default_name() {
  std::string name;
  for (const session::Handle& handle : get_sim_training()->get_state().handles) {
    if (!handle.is_hidden && handle.is_default) name += handle.name;
  }
  return name;
}

void open_handle_edit() {
  open_equipment("Handles");
  tap("Add handle");
  if (!type_and_finish("travel")) return;
  tap("Yes");
  tap("Save");
  expect(get_default_name() == "travel", "not one default, the new handle");
  tap_back();
  tap("travel");
  tap("Delete handle");
  expect_text("Delete travel?");
  check_page("settings handle delete");
  tap("Cancel");
  expect(count_shown_handles() == 2, "CANCEL deleted");
  tap("Delete handle");
  tap("Delete");
  expect_text("Handles");
  expect_no_text("travel");
  expect(count_shown_handles() == 1, "the handle is not deleted");
  expect(get_default_name() == "Dumbbell handle", "the default did not go back");
  // For the screenshot.
  tap("Dumbbell handle");
}

}  // namespace

void add_sim_scenarios_settings(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings", open_list);
  add_sim_scenario(scenarios, "settings.bottom", open_bottom);
  add_sim_scenario(scenarios, "settings.theme_persists", open_theme_persists);
  add_sim_scenario(scenarios, "settings.about", open_about);
  add_sim_scenario(scenarios, "settings.target", open_target);
  add_sim_scenario(scenarios, "settings.target_full", open_target_full);
  add_sim_scenario(scenarios, "settings.chips", open_chips);
  add_sim_scenario(scenarios, "settings.chips.add", open_chips_add);
  add_sim_scenario(scenarios, "settings.chips.discard", open_chips_discard);
  add_sim_scenario(scenarios, "settings.chips.full", open_chips_full);
  add_sim_scenario(scenarios, "settings.handles", open_handles);
  add_sim_scenario(scenarios, "settings.handle", open_handle);
  add_sim_scenario(scenarios, "settings.handle.edit", open_handle_edit);
  add_sim_scenario(scenarios, "settings.handle.name", open_handle_name);
  add_sim_scenario(scenarios, "settings.handle.new", open_handle_new);
  add_sim_scenario(scenarios, "settings.chips.layer", open_chips_layer);
}

}  // namespace sim
