// SETTINGS (settings/ui/settings_page.h) in the real app on the demo journal; its rows open groups (GLOSSARY
// "Settings group", SettingsGroup.dc.html):
//   settings                 the list's top: rows at x 20, values at the right, the thumb
//   settings.reminders       the Reminders group: three steppers on one column
//   settings.screen_group    the Screen group: BRIGHTNESS, SCREEN OFF, LOOK
//   settings.media_group     the Media group: PLAYER, VOLUME, then Trigger buttons
//   settings.bottom          scrolled to SYSTEM
//   settings.theme_persists  the other theme at once, after a restart, and back
//   settings.about           the About page, and back to the list where it was
//   settings.target          three taps on + write one record; HOME reads it
//   settings.target_full      a full journal: the row goes back and the section says so
//   settings.target_read_only, settings.plates.read_only  a journal that takes nothing: the line says why
//   settings.plates           Weight plates: a row per plate, the steppers on one column
//   settings.plates.add       ADD PLATE's layer; 1.25 kg becomes a row; SAVE writes one record
//   settings.plates.discard   back after a change asks: CANCEL keeps it, DISCARD writes nothing
//   settings.plates.full      a full journal: the page and its change stay, and it says so
//   settings.handles          Handles: the default tagged
//   settings.handle           a new handle: the name page first, DONE, SAVE
//   settings.handle.edit      the default: another one, DELETE HANDLE asks and deletes
//   settings.wifi             Hemma joined, with its signal; FORGET asks, then the page has no network
//   settings.wifi.confirm     the forget question
//   settings.wifi.join        JOIN ANOTHER NETWORK: setup's list with a back; Grannen joins; Hemma is saved
//   settings.wifi.page        a joined and a saved network
//   settings.wifi.password    JOIN ANOTHER NETWORK, a refused password, then the right one
//   settings.wifi.failed      a saved network that does not join; a forget that cannot be written
//   settings.rotation         SCREEN's last row, Screen rotation, at 0°; settings.rotation_90, _180, _270 turned
//   settings.rotation_persists  180° at once (the list keeps its place), before the boot screen after a restart
//   home.rotation_90, home.rotation_180  HOME turned, as the panel shows it
//   walk settings.rotation_touch  the finger taps the turned picture where it shows: 270° (at 90°), 180° (at
//                             270°), then Sleep (at 180°) opens its page
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_wifi_radio.h"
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
#include "ui_kit/palette.h"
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
bool is_group = false;  // set by open_group: the list is the group page's column
lv_obj_t* get_list() {
  return is_group ? lv_obj_get_child(lv_screen_active(), 2) : lv_obj_get_child(get_content(), 0);
}
// The list holds, per section: its header (none in a group of one section), its rows' block and its notice.
int32_t section_size() { return is_group && lv_obj_get_child_count(get_list()) == 2 ? 2 : 3; }
lv_obj_t* get_row(int32_t section, int32_t row) {
  const int32_t size = section_size();
  return lv_obj_get_child(lv_obj_get_child(get_list(), section * size + size - 2), row);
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

void check_state(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

void open_tab(const AppStart& start) {
  is_group = false;
  start_sim_app(start);
  tap_sim_text("SETTINGS");
  settle();
}

// The tab, then one of its groups.
void open_group(std::string_view group, const AppStart& start = {}) {
  open_tab(start);
  tap_sim_text(group);
  settle();
  is_group = true;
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
  expect_text("Reminders");
  expect_text("2 days a week");
  expect_text("Rest alarm");
  expect_text("12 plates · 2 handles");
  expect_text("Device");
  expect_text("Screen");
  expect_text("Media");
  expect(find_sim_tap_target("Reminders") != nullptr, "a group's row takes no tap");
  check_tab_layout("settings layout");
  check_state("settings");
  expect(get_area(get_row(0, 0)).x1 == 20, "the rows do not start at x 20");
  expect(get_area(get_row(0, 0)).x2 == 459, "the rows do not end at x 459");
  expect(get_area(lv_obj_get_child(get_row(1, 0), -1)).x2 == 459, "a link's chevron does not end at x 459");
  const lv_area_t list = get_area(get_list());
  lv_refr_now(nullptr);
  expect(is_sim_pixel(470, list.y1 + 20, ui_kit::kColorOff), "no thumb at x 470");
}

// Reminders: the three steppers on one column; a row that takes no tap presses nothing.
void open_reminders() {
  open_group("Reminders");
  expect_text("Weekly target");
  expect_text("2 days");
  expect_text("3 days");
  expect_text("1 day");
  expect(find_sim_tap_target("Weekly target") == nullptr, "an inert row's words take a tap");
  for (const int32_t button : {0, 2}) {
    const lv_area_t first = get_area(lv_obj_get_child(get_control(0, 0), button));
    for (const int32_t row : {1, 2}) {
      const lv_area_t other = get_area(lv_obj_get_child(get_control(0, row), button));
      expect(first.x1 == other.x1 && first.x2 == other.x2, "the steppers' buttons don't line up");
    }
  }
  check_page_layout("settings reminders");
  check_state("settings reminders");
}

void open_screen_group() {
  open_group("Screen");
  expect_text("Brightness");
  expect_text("Relative brightness");
  expect_text("Auto-dim");
  expect_text("Screen off");
  check_state("settings screen group");
}

void open_media_group() {
  open_group("Media");
  expect_text("Player");
  expect_text("Media player");
  expect_text("Playback control");
  expect_text("Volume");
  expect_text("Volume control");
  expect_text("Volume level");
  lv_obj_scroll_to_y(get_list(), lv_obj_get_scroll_bottom(get_list()), LV_ANIM_OFF);
  settle();
  expect_text("Trigger buttons");
  check_state("settings media group");
}

void open_bottom() {
  open_tab({});
  scroll_to_bottom();
  expect_text("System");
  expect_text("V" + ui_kit::get_version_text());
  expect_text("Hemma");
  expect_text("Server");
  check_state("settings bottom");
}

// The Theme row into view.
void show_theme_row() {
  lv_obj_scroll_to_y(get_list(), 0, LV_ANIM_OFF);
  settle();
  lv_obj_scroll_to_view_recursive(get_row(2, 0), LV_ANIM_OFF);  // Theme, LOOK's first
  settle();
}

void open_theme_persists() {
  const bool is_run_light = ui_kit::get_appearance() == ui_kit::Appearance::light;
  const lv_color_t own = lv_color_hex(is_run_light ? 0xFFFFFF : 0x0B1016);
  const lv_color_t other = lv_color_hex(is_run_light ? 0x0B1016 : 0xFFFFFF);
  const char* other_word = is_run_light ? "Dark" : "Light";
  const char* own_word = is_run_light ? "Light" : "Dark";

  open_group("Screen");
  show_theme_row();
  expect(is_sim_pixel(240, 200, own), "(240, 200) is not the run's background");
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  tap_sim_text(other_word);
  settle();
  expect(is_sim_pixel(240, 200, other), "(240, 200) is not the other background");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "the list moved with the theme");

  stop_sim_app();
  start_sim_app({.stops_at_boot_screen = true, .keeps_stores = true});
  settle();
  // The boot screen has its own background (DESIGN-LANGUAGE "Boot screen exception").
  const lv_color_t boot_other = lv_color_hex((is_run_light ? ui_kit::kBootDarkRgb : ui_kit::kBootLightRgb).background);
  expect(is_sim_pixel(240, 200, boot_other), "the boot screen is not in the chosen theme");

  stop_sim_app();
  open_group("Screen", {.keeps_stores = true});
  show_theme_row();
  expect(is_sim_pixel(240, 200, other), "the theme did not survive the restart");
  check_state("settings other theme");
  tap_sim_text(own_word);
  settle();
  expect(is_sim_pixel(240, 200, own), "(240, 200) is not the run's background again");
}

// Screen rotation (GLOSSARY): the Screen group's last row into view, the list's foot.
lv_obj_t* get_rotation_row() { return get_row(2, 1); }

void show_rotation_row() {
  lv_obj_scroll_to_view_recursive(get_rotation_row(), LV_ANIM_OFF);
  settle();
}

lv_display_rotation_t get_rotation() { return lv_display_get_rotation(lv_display_get_default()); }

// Whether Screen rotation's segment at index is the selected one.
bool is_rotation_selected(int32_t index) {
  lv_obj_t* segments = get_control(2, 1);
  return lv_obj_has_state(lv_obj_get_child(segments, index), LV_STATE_CHECKED);
}

void open_rotation(std::optional<int32_t> rotation_deg) {
  open_group("Screen", {.rotation_deg = rotation_deg});
  show_rotation_row();
  expect_text("Screen rotation");
  for (const char* angle : {"0°", "90°", "180°", "270°"}) expect_text(angle);
  const int32_t deg = rotation_deg.value_or(0);
  expect(is_rotation_selected(deg / 90), "the stored rotation's segment is not selected");
  expect(get_rotation() == static_cast<lv_display_rotation_t>(deg / 90), "the screen is not turned as stored");
  expect(get_area(get_rotation_row()).y2 <= 480, "the Screen rotation row is off the screen");
  check_state("settings rotation");
}

void open_rotation_persists() {
  open_group("Screen");
  show_rotation_row();
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  tap_sim_text("180°");
  settle();
  expect(get_rotation() == LV_DISPLAY_ROTATION_180, "180° did not turn the screen at once");
  expect(get_sim_stores().display->read_string("rotation_deg").value_or("") == "180", "180° was not stored");
  expect(std::ranges::count(get_sim_app_log(), std::string("screen: rotation 180")) == 1, "no rotation log line");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "the list moved with the rotation");
  expect(is_rotation_selected(2), "180° is not selected");

  stop_sim_app();
  expect(get_rotation() == LV_DISPLAY_ROTATION_0, "a stopped run kept the rotation");
  start_sim_app({.stops_at_boot_screen = true, .keeps_stores = true});
  settle();
  expect(get_rotation() == LV_DISPLAY_ROTATION_180, "the boot screen is not turned");

  stop_sim_app();
  open_group("Screen", {.keeps_stores = true});
  show_rotation_row();
  expect(get_rotation() == LV_DISPLAY_ROTATION_180, "the rotation did not survive the restart");
  expect(is_rotation_selected(2), "180° is not selected after the restart");
  check_state("settings rotation persists");
}

void open_home_rotated(int32_t rotation_deg) {
  start_sim_app({.rotation_deg = rotation_deg});
  settle();
  expect_text("Next");
  expect_text("This week");
  expect(get_rotation() == static_cast<lv_display_rotation_t>(rotation_deg / 90), "HOME is not turned");
}

// The tap before turned the screen: the screen service logged it and LVGL turns this way now.
SimStep make_turned_check(int32_t rotation_deg) {
  return {.run =
              [rotation_deg] {
                const std::string line = "screen: rotation " + std::to_string(rotation_deg);
                expect(std::ranges::count(get_sim_app_log(), line) == 1, "no '" + line + "'");
                expect(get_rotation() == static_cast<lv_display_rotation_t>(rotation_deg / 90), "not turned");
              },
          .wait_ms = 0};
}

std::vector<SimStep> make_rotation_touch_walk() {
  const std::string shots = "build/sim-walks/settings.rotation_touch/";
  return {{.tap_text = "270°", .shot = shots + "rotation-270.png"},
          make_turned_check(270),
          {.tap_text = "180°", .shot = shots + "rotation-180.png"},
          make_turned_check(180),
          {.tap_text = "Sleep", .expect_text = "Sleep schedule", .shot = shots + "sleep-page-180.png"}};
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
  expect_text("Wi-Fi");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "back did not return to the same place");
  tap_sim_text("About");
  settle();
}

void open_target() {
  open_group("Reminders");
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
  // Leaving the group writes at once.
  tap_step(0, 0);
  lv_obj_send_event(lv_obj_get_child(get_content(), 0), LV_EVENT_CLICKED, nullptr);  // the header's back
  settle();
  is_group = false;
  expect(get_sim_training()->get_state().settings.weekly_target == 4, "leaving the group did not write");
  expect_text("4 days a week");
  tap_sim_text("Reminders");
  settle();
  is_group = true;
  tap_step(0, 2);
  advance_sim_app(1'600);
  lv_obj_send_event(lv_obj_get_child(get_content(), 0), LV_EVENT_CLICKED, nullptr);
  settle();
  is_group = false;
  tap_sim_text("HOME");
  settle();
  expect_text("1 / 5");  // this week of the new target
  tap_sim_text("SETTINGS");
  settle();
  expect_text("5 days a week");
}

void open_target_full() {
  open_group("Reminders", {.is_journal_full = true});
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

// A journal that takes nothing: the line says why, not "Try again".
void open_target_read_only() {
  open_group("Reminders", {.is_journal_read_only = true});
  tap_step(0, 2);
  advance_sim_app(1'600);
  settle();
  expect_text("2 days");
  expect_text("Newer log version. Nothing is saved");
  expect_no_text("Not saved. Try again");
  check_state("settings read only");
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
  open_group("Equipment", start);
  tap(row);
}

int32_t get_plate_count(int32_t weight_g) {
  int32_t count = 0;
  for (const session::WeightPlate& plate : get_sim_training()->get_state().plates) {
    if (plate.weight_g == weight_g && !plate.is_hidden) count += plate.count;
  }
  return count;
}

void open_plates() {
  open_equipment("Weight plates");
  expect_text("Weight plates");
  expect_text("2.5 kg");
  expect_text("0.5 kg");
  expect_text("Add plate");
  expect_text("09:41");
  expect_no_text("Unsaved changes");
  expect(!is_save_enabled(), "SAVE is ready with nothing changed");
  for (const int32_t button : {0, 2}) {
    const lv_area_t first = get_area(get_step_button(0, button));
    const lv_area_t second = get_area(get_step_button(1, button));
    expect(first.x1 == second.x1 && first.x2 == second.x2, "the steppers' buttons don't line up");
  }
  check_page("settings plates");
}

void open_plates_add() {
  open_equipment("Weight plates");
  const size_t before = count_records("weight_chip");
  tap("Add plate");
  expect_text("1.25 kg");
  check_page("settings plates layer");
  tap("Add");
  expect_text("1.25 kg");
  expect_text("Unsaved changes");
  expect(is_save_enabled(), "SAVE is not ready after a new plate");
  expect(count_records("weight_chip") == before, "a plate was written before SAVE");
  check_page("settings plates unsaved");
  tap("Save");
  expect(count_records("weight_chip") == before + 1, "SAVE did not write one record");
  expect(get_plate_count(1250) == 1, "the new plate is not stored");
  expect_text("1.25 kg");
  expect_no_text("Unsaved changes");
  // Count 0 and SAVE: hidden, and the row goes; adding the weight brings the same record back.
  tap_page_step(1, 0);
  tap("Save");
  expect_no_text("1.25 kg");
  expect(get_plate_count(1250) == 0, "a plate at count 0 is still shown");
  const size_t plates = get_sim_training()->get_state().plates.size();
  tap("Add plate");
  tap("Add");
  tap("Save");
  expect(get_sim_training()->get_state().plates.size() == plates, "the weight got a second record");
  expect(get_plate_count(1250) == 1, "the plate did not come back");
  tap_back();
  expect_text("13 plates");
}

void open_plates_discard() {
  open_equipment("Weight plates");
  const size_t before = count_records("weight_chip");
  tap_page_step(0, 2);
  expect_text("5");
  expect_text("Unsaved changes");
  tap_back();
  expect_text("Discard changes?");
  check_page("settings plates discard");
  tap("Cancel");
  expect_text("5");
  expect_text("Unsaved changes");
  tap_back();
  tap("Discard");
  expect_text("Handles");  // back on the Equipment group
  expect_text("12 plates");
  expect(count_records("weight_chip") == before, "a discarded change was written");
  // And again, for the screenshot.
  tap("Weight plates");
  tap_page_step(0, 2);
  tap_back();
}

void open_plates_full() {
  open_equipment("Weight plates", {.is_journal_full = true});
  tap_page_step(0, 2);
  expect_no_text("Not saved. Try again");
  tap("Save");
  expect_text("Not saved. Try again");
  expect_text("5");
  expect_text("Unsaved changes");
  check_page("settings plates full");
}

void open_plates_read_only() {
  open_equipment("Weight plates", {.is_journal_read_only = true});
  tap_page_step(0, 2);
  tap("Save");
  expect_text("Newer log version. Nothing is saved");
  expect_no_text("Not saved. Try again");
  check_page("settings plates read only");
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
  expect_text("Weight (kg)");  // the unit in the label, the number alone (owner 2026-12-29)
  expect_text("1.25");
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
  expect_text("1.5");
  expect(count_records("handle") == before, "a handle was written before SAVE");
  check_page("settings handle new");
  tap("Save");
  expect(count_records("handle") == before + 1, "SAVE did not write one record");
  expect_text("Delete handle");
  expect_no_text("Unsaved changes");
}

// The layer and the name page on their own, for the screenshots.
void open_plates_layer() {
  open_equipment("Weight plates");
  tap("Add plate");
  expect_text("1.25 kg");
  check_page("settings plates layer shot");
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

// ---- The Wi-Fi page ----

bool is_above(const char* upper, const char* lower) {
  const auto first = app::find_label_centre(upper);
  const auto second = app::find_label_centre(lower);
  return first && second && first->y < second->y;
}

void check_no_names_logged() {
  for (const std::string& line : get_sim_app_log()) {
    for (const char* name : {"Hemma", "Grannen"}) {
      expect(line.find(name) == std::string::npos, "the log has a network's name: '" + line + "'");
    }
  }
}

// The network's row on the Wi-Fi page: the object a tap on its name reaches.
lv_obj_t* find_network_row(const char* name) {
  const auto centre = app::find_label_centre(name);
  if (!centre) return nullptr;
  lv_point_t point = *centre;
  lv_obj_t* at = lv_indev_search_obj(lv_screen_active(), &point);
  while (at != nullptr && lv_obj_get_width(at) != 440) at = lv_obj_get_parent(at);
  return at;
}

void open_wifi(const AppStart& start = {}) {
  open_tab(start);
  scroll_to_bottom();
  tap("Wi-Fi");
  advance_sim_app(1'000);
  settle();
}

// From the Wi-Fi page: JOIN ANOTHER NETWORK, the scan answered.
void open_wifi_list() {
  tap("Join another network");
  advance_sim_app(1'000);
  settle();
}

void open_wifi_joined() {
  open_wifi();
  expect_text("Joined");
  expect_text("Hemma");
  expect_no_text("HEMMA");
  expect_no_text("Saved");
  expect_text("Join another network");
  expect_text("09:41");
  lv_obj_t* row = find_network_row("Hemma");
  // The name, the padlock and the fan.
  expect(row != nullptr && lv_obj_get_child_count(row) == 3, "Hemma's row has no padlock and signal");
  check_page("settings wifi");
  tap("Hemma");
  expect_text("Forget Hemma?");
  tap("Cancel");
  expect_text("Hemma");
  expect(get_sim_stores().network != nullptr && get_sim_radio() != nullptr, "no app");
  tap("Hemma");
  tap("Forget");
  settle();
  expect_no_text("Joined");
  expect_no_text("Hemma");
  expect_no_text("Saved");
  expect_no_text("Not saved. Try again");
  expect_text("Join another network");
  expect_text("Wi-Fi");
  expect_text("09:41");
  check_page("settings wifi forgotten");
  // It stays on Settings: back, and the row says so.
  tap_back();
  expect_text("Not connected");
  tap("Wi-Fi");
  check_no_names_logged();
}

void open_wifi_confirm() {
  open_wifi();
  tap("Hemma");
  expect_text("Forget Hemma?");
  expect_text("Forget");
  check_page("settings wifi confirm");
}

void open_wifi_join() {
  open_wifi();
  open_wifi_list();
  expect_text("Choose your network");
  expect_text("Grannen");
  expect_text("09:41");
  expect(lv_obj_get_child_count(get_header()) == 2, "the list's header has no back");
  check_page("settings wifi list");
  tap_back();
  expect_text("Joined");
  expect_text("Join another network");
  open_wifi_list();
  tap("Grannen");
  advance_sim_app(2'000);
  settle();
  expect_text("Joined");
  expect_text("Saved");
  lv_obj_t* joined = find_network_row("Grannen");
  lv_obj_t* saved = find_network_row("Hemma");
  expect(joined != nullptr && saved != nullptr && get_area(joined).y1 < get_area(saved).y1,
         "Grannen is not joined above the saved Hemma");
  // The open network's row: the name and the fan.
  expect(joined != nullptr && lv_obj_get_child_count(joined) == 2, "Grannen's row has no signal");
  // A saved network's tap joins it (the demo radio answers at once: "Joining…" is settings.wifi.failed's).
  tap("Hemma");
  advance_sim_app(2'000);
  settle();
  joined = find_network_row("Hemma");
  saved = find_network_row("Grannen");
  expect(joined != nullptr && saved != nullptr && get_area(joined).y1 < get_area(saved).y1,
         "Hemma is not joined again above Grannen");
  expect(get_sim_radio()->get_join_count() > 0, "no join");
  // Forgetting the joined one leaves it and joins the other saved network.
  tap("Hemma");
  tap("Forget");
  advance_sim_app(5'000);
  settle();
  expect_text("Joined");
  expect_text("Grannen");
  expect_no_text("Hemma");
  expect_no_text("Saved");
  check_no_names_logged();
}

void open_wifi_page() {
  open_wifi();
  open_wifi_list();
  tap("Grannen");
  advance_sim_app(2'000);
  settle();
  expect_text("Saved");
  check_page("settings wifi page");
}

void open_wifi_password() {
  open_wifi();
  tap("Hemma");
  tap("Forget");
  open_wifi_list();
  tap("Hemma");
  WalkSteps wrong("settings.wifi.password", copy::Language::en);
  wrong.type("wrongpass").tap("123").type("1");
  wrong.tap_key("Join", {}, 3'000);
  if (!run_sim_walk(wrong.take())) return;
  settle();
  expect_text("Incorrect password");
  tap_back();
  expect_text("Choose your network");
  tap("Hemma");
  WalkSteps right("settings.wifi.password", copy::Language::en);
  right.type_password({});
  right.tap_key("Join", {}, 3'000);
  if (!run_sim_walk(right.take())) return;
  settle();
  expect_text("Joined");
  expect_text("Hemma");
  expect_text("Join another network");
  check_no_names_logged();
}

void open_wifi_failed() {
  open_wifi();
  open_wifi_list();
  tap("Grannen");
  advance_sim_app(2'000);
  settle();
  get_sim_radio()->set_router_down(true);
  settle();
  expect_no_text("Joined");
  tap("Hemma");
  expect_text("Joining\xE2\x80\xA6");
  advance_sim_app(40'000);
  settle();
  expect_no_text("Joining\xE2\x80\xA6");
  expect_text("Can't join the network");
  get_sim_radio()->set_router_down(false);
  advance_sim_app(60'000);
  settle();
  expect_text("Joined");
  set_sim_network_store_refusing(true);
  const char* joined = is_above("Hemma", "Saved") ? "Hemma" : "Grannen";
  tap(joined);
  tap("Forget");
  settle();
  expect_text("Not saved. Try again");
  expect_no_text(joined);
  check_page("settings wifi failed");
  set_sim_network_store_refusing(false);
}

}  // namespace

void add_sim_scenarios_settings(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings", open_list);
  add_sim_scenario(scenarios, "settings.bottom", open_bottom);
  add_sim_scenario(scenarios, "settings.reminders", open_reminders);
  add_sim_scenario(scenarios, "settings.screen_group", open_screen_group);
  add_sim_scenario(scenarios, "settings.media_group", open_media_group);
  add_sim_scenario(scenarios, "settings.theme_persists", open_theme_persists);
  add_sim_scenario(scenarios, "settings.about", open_about);
  add_sim_scenario(scenarios, "settings.target", open_target);
  add_sim_scenario(scenarios, "settings.target_full", open_target_full);
  add_sim_scenario(scenarios, "settings.target_read_only", open_target_read_only);
  add_sim_scenario(scenarios, "settings.plates", open_plates);
  add_sim_scenario(scenarios, "settings.plates.add", open_plates_add);
  add_sim_scenario(scenarios, "settings.plates.discard", open_plates_discard);
  add_sim_scenario(scenarios, "settings.plates.full", open_plates_full);
  add_sim_scenario(scenarios, "settings.plates.read_only", open_plates_read_only);
  add_sim_scenario(scenarios, "settings.handles", open_handles);
  add_sim_scenario(scenarios, "settings.handle", open_handle);
  add_sim_scenario(scenarios, "settings.handle.edit", open_handle_edit);
  add_sim_scenario(scenarios, "settings.handle.name", open_handle_name);
  add_sim_scenario(scenarios, "settings.handle.new", open_handle_new);
  add_sim_scenario(scenarios, "settings.plates.layer", open_plates_layer);
  add_sim_scenario(scenarios, "settings.wifi", open_wifi_joined);
  add_sim_scenario(scenarios, "settings.wifi.confirm", open_wifi_confirm);
  add_sim_scenario(scenarios, "settings.wifi.join", open_wifi_join);
  add_sim_scenario(scenarios, "settings.wifi.page", open_wifi_page);
  add_sim_scenario(scenarios, "settings.wifi.password", open_wifi_password);
  add_sim_scenario(scenarios, "settings.wifi.failed", open_wifi_failed);
  add_sim_scenario(scenarios, "settings.rotation", [] { open_rotation(std::nullopt); });
  add_sim_scenario(scenarios, "settings.rotation_90", [] { open_rotation(90); });
  add_sim_scenario(scenarios, "settings.rotation_180", [] { open_rotation(180); });
  add_sim_scenario(scenarios, "settings.rotation_270", [] { open_rotation(270); });
  add_sim_scenario(scenarios, "settings.rotation_persists", open_rotation_persists);
  add_sim_scenario(scenarios, "home.rotation_90", [] { open_home_rotated(90); });
  add_sim_scenario(scenarios, "home.rotation_180", [] { open_home_rotated(180); });
  add_sim_walk(scenarios, "settings.rotation_touch", make_rotation_touch_walk(), [] {
    open_group("Screen", {.rotation_deg = 90});
    show_rotation_row();
  });
}

}  // namespace sim
