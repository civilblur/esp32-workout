// ROUTINES (routines/ui/routines_page.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   routines                 the rotation, Routine A and B with when each was last done, ADD ROUTINE
//   routines.empty_rotation  no rotation: the rows alone
//   routines.next_day        a day on with the tab open: the days are counted again
//   routines.many            five routines: a finger drags the list to the last one, a tap opens it, back and a rebuild
//                            keep it there
// The routine editor (routines/ui/routine_edit_page.h), from ROUTINES' rows:
//   routine_edit             Routine B's top: name, type, the exercises and the variant block's row
//   routine_edit.bottom      scrolled: VARIANTS, ADD VARIANT, DELETE ROUTINE
//   routine_edit.order       REORDER on, a row moved up: its name in the accent, SAVE ready
//   routine_edit.add         the ADD EXERCISE layer; a tap adds a row
//   routine_edit.type        the type layer
//   routine_edit.discard     back after a change asks: CANCEL keeps it, DISCARD writes nothing
//   routine_edit.save        SAVE writes one record and leaves
//   routine_edit.save_failed a full journal: the page and its change stay, and it says so
//   routine_edit.new         ADD ROUTINE: the name page first; NEW EXERCISE; an empty routine can't be saved
//   routine_edit.delete      Routine A deleted: out of ROUTINES, the rotation and HOME
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "app/find_label.h"
#include "demo/memory_journal_files.h"
#include "history/service/training_store.h"
#include "journal/model/seed_records.h"
#include "lvgl.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "sim_walk_steps.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("routines: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

lv_obj_t* get_content() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_list() { return lv_obj_get_child(get_content(), 0); }
// The rows' block is the list's last child.
lv_obj_t* get_rows() { return lv_obj_get_child(get_list(), -1); }
lv_obj_t* get_add_button() { return lv_obj_get_child(lv_obj_get_child(get_content(), 1), 0); }

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

void open_tab(const AppStart& start) {
  start_sim_app(start);
  tap_sim_text("ROUTINES");
  settle();
}

void check_tab(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout(what);
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

void check_edges() {
  for (uint32_t index = 0; index < lv_obj_get_child_count(get_rows()); ++index) {
    lv_obj_t* row = lv_obj_get_child(get_rows(), static_cast<int32_t>(index));
    expect(get_area(row).x1 == 20, "a row does not start at x 20");
    expect(get_area(lv_obj_get_child(row, -1)).x2 == 459, "a chevron does not end at x 459");
    expect(lv_obj_has_flag(row, LV_OBJ_FLAG_CLICKABLE), "a row takes no tap");
  }
  expect(get_area(get_add_button()).x2 == 459, "ADD ROUTINE does not end at x 459");
  expect(lv_obj_has_flag(get_add_button(), LV_OBJ_FLAG_CLICKABLE), "ADD ROUTINE takes no tap");
}

void open_routines() {
  open_tab({});
  expect_text("Rotation");
  expect_text("Routine A");
  expect_text("Routine B");
  expect_text("Full body · variants A1, A2");
  expect_text("Full body · variants B1, B2");
  expect_text("Last done");
  expect_text("Add routine");
  expect(lv_obj_get_child_count(get_rows()) == 2, "not two rows");
  check_edges();
  check_tab("routines");
}

void open_empty_rotation() {
  journal::Record rotation;  // a newer version of the seed's one rotation
  for (const journal::Record& seed : journal::get_seed_records()) {
    if (seed.kind == journal::RecordKind::rotation) rotation = seed;
  }
  rotation.changed_at_ms = 1;
  routines::Rotation empty = routines::make_seed_rotation();
  empty.routine_ids.clear();
  rotation.data = routines::encode_rotation_data(empty);
  // The demo history follows the rotation: without it here, the seeds alone.
  open_tab({.history = AppStart::History::none, .extra_records = {rotation}});
  expect(!is_shown("Rotation"), "ROTATION shows with no rotation");
  expect_text("Routine A");
  expect_text("Never");
  check_edges();
  check_tab("routines.empty_rotation");
}

void open_next_day() {
  open_tab({});
  expect_text("3 days ago · A1");
  advance_sim_app(24 * 60 * 60 * 1000);
  settle();
  expect_text("4 days ago · A1");
  check_edges();
  check_tab("routines.next_day");
}

void drag(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  SimStep step;
  step.drag = std::array<int32_t, 4>{x0, y0, x1, y1};
  step.wait_ms = 1000;  // the throw comes to rest
  run_sim_walk(std::span<const SimStep>(&step, 1));
  lv_obj_update_layout(lv_screen_active());
}

// Three more routines, out of the rotation.
std::vector<journal::Record> make_more_routines() {
  std::vector<journal::Record> records;
  routines::Routine routine = routines::make_seed_routines().front();
  for (const char* name : {"Routine C", "Routine D", "Routine E"}) {
    journal::Record record;
    record.id.bytes.fill(static_cast<uint8_t>(name[8]));
    record.kind = journal::RecordKind::routine;
    record.changed_at_ms = 1;
    routine.name = name;
    record.data = routines::encode_routine_data(routine);
    records.push_back(std::move(record));
  }
  return records;
}

void open_many() {
  start_sim_finger();
  open_tab({.extra_records = make_more_routines()});
  expect(lv_obj_get_child_count(get_rows()) == 5, "not five rows");
  lv_obj_t* last = lv_obj_get_child(get_rows(), -1);
  expect(get_area(last).y2 > get_area(get_list()).y2, "five rows fit without scrolling");

  // A finger on the rotation, not on a row, scrolls too.
  drag(240, 70, 240, 45);
  expect(lv_obj_get_scroll_y(get_list()) > 0, "a drag on the rotation did not scroll");
  if (has_sim_failure()) return;
  lv_obj_scroll_to_y(get_list(), 0, LV_ANIM_OFF);
  drag(240, 330, 240, 60);
  drag(240, 330, 240, 60);

  const lv_area_t row = get_area(last);
  expect(row.y1 >= get_area(get_list()).y1 && row.y2 <= get_area(get_list()).y2,
         "the drag did not bring the last row into the list");
  expect(row.y2 < get_area(get_add_button()).y1, "the last row is not above ADD ROUTINE");
  if (has_sim_failure()) return;  // a tap where the row should be would land on the tab bar
  lv_point_t centre{(row.x1 + row.x2) / 2, (row.y1 + row.y2) / 2};
  expect(lv_indev_search_obj(lv_screen_active(), &centre) == last, "something covers the last row");
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  check_tab("routines.many");
  SimStep tap;  // the editor takes the tab's place; back returns to the same place
  tap.tap_at = {{centre.x, centre.y}};
  run_sim_walk(std::span<const SimStep>(&tap, 1));
  settle();
  expect_text("Save");
  if (has_sim_failure()) return;
  lv_obj_send_event(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0), LV_EVENT_CLICKED, nullptr);
  settle();
  expect_text("Routine E");
  if (has_sim_failure()) return;
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "back from the editor lost the scroll");

  // A new day builds the tab again, where it was.
  advance_sim_app(24 * 60 * 60 * 1000);
  settle();
  expect_text("4 days ago · A1");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "the rebuild lost the scroll");
}

// ---- The routine editor ----

// The page: the status bar, the header, the refused save's line, the column (its sections).
lv_obj_t* get_header() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_column() { return lv_obj_get_child(lv_screen_active(), 3); }
lv_obj_t* get_section(int32_t section) { return lv_obj_get_child(get_column(), section); }
lv_obj_t* get_edit_row(int32_t section, int32_t row) {
  return lv_obj_get_child(lv_obj_get_child(get_section(section), 1), row);
}
lv_obj_t* get_save_button() { return lv_obj_get_child(lv_obj_get_child(get_header(), -1), 1); }
bool is_save_enabled() { return lv_obj_has_flag(get_save_button(), LV_OBJ_FLAG_CLICKABLE); }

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

void scroll_column_to(int32_t y) {
  lv_obj_scroll_to_y(get_column(), y, LV_ANIM_OFF);
  settle();
}

void scroll_to_bottom() {
  scroll_column_to(lv_obj_get_scroll_y(get_column()) + lv_obj_get_scroll_bottom(get_column()));
}

void scroll_to(lv_obj_t* obj) {
  lv_obj_scroll_to_view_recursive(obj, LV_ANIM_OFF);
  settle();
}

size_t count_records(const std::string& kind) {
  const std::string month = get_sim_stores().journal->read_file("2026-12.jl").value_or("");
  const std::string wanted = R"("kind":")" + kind + '"';
  size_t count = 0;
  for (size_t at = month.find(wanted); at != std::string::npos; at = month.find(wanted, at + 1)) ++count;
  return count;
}

void open_editor(std::string_view routine, const AppStart& start = {}) {
  start_sim_finger();
  open_tab(start);
  tap(routine);
}

const routines::Routine* find_routine(std::string_view name) {
  for (const routines::Routine& routine : get_sim_training()->get_state().routines) {
    if (routine.name == name) return &routine;
  }
  return nullptr;
}

// Below the header so that it can be tapped, then the tap.
void add_to_main(std::string_view exercise) {
  scroll_to(lv_obj_get_child(get_section(1), -1));
  tap("Add exercise");
  lv_obj_t* body = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), -1), 0), 1);
  lv_obj_t* list = lv_obj_get_child(body, 0);
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_t* row = lv_obj_get_child(list, static_cast<int32_t>(index));
    scroll_to(row);
    if (is_shown(exercise)) break;
  }
  tap(exercise);
}

void open_editor_top() {
  open_editor("Routine B");
  for (const char* text : {"ROUTINES", "Save", "Routine", "Name", "Routine B", "Type", "Full body", "Exercises",
                           "Reorder", "Deadlifts", "3 × 8", "Variant", "B1 or B2", "09:41"}) {
    expect_text(text);
  }
  expect(!is_shown("Unsaved changes"), "unsaved with nothing changed");
  expect(!is_save_enabled(), "SAVE is ready with nothing changed");
  for (int32_t row = 0; row < 5; ++row) {
    expect(get_area(get_edit_row(1, row)).x1 == 20, "a row does not start at x 20");
    expect(get_area(lv_obj_get_child(get_edit_row(1, row), -1)).x2 == 459, "a chevron does not end at x 459");
  }
  check_page("routine_edit");
}

void open_editor_bottom() {
  open_editor("Routine B");
  scroll_to(get_edit_row(2, 0));
  for (const char* text : {"Variants", "B1", "Next", "Add to B1"}) expect_text(text);
  check_page("routine_edit.bottom variants");
  scroll_to_bottom();
  for (const char* text : {"B2", "Add to B2", "Add variant", "Delete routine"}) expect_text(text);
  check_page("routine_edit.bottom");
}

// The arrows of a main-list row in reorder mode: up (0) or down (1).
lv_obj_t* get_arrow(int32_t row, int32_t which) {
  return lv_obj_get_child(lv_obj_get_child(get_edit_row(1, row), -1), which);
}

void tap_obj(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  SimStep step;
  step.tap_at = {{(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2}};
  run_sim_walk(std::span<const SimStep>(&step, 1));
  settle();
}

void open_editor_order() {
  open_editor("Routine B");
  tap("Reorder");
  scroll_column_to(165);  // the mockup's place: the five rows and ADD EXERCISE
  expect(!lv_obj_has_flag(get_arrow(0, 0), LV_OBJ_FLAG_CLICKABLE), "the first row's up is not off");
  expect(!lv_obj_has_flag(get_arrow(4, 1), LV_OBJ_FLAG_CLICKABLE), "the last row's down is not off");
  expect(is_shown("Deadlifts") && !is_shown("3 × 8"), "values show in reorder mode");
  tap_obj(get_arrow(3, 0));  // the reverse raises over the variant block
  expect(is_shown("Unsaved changes"), "a move is no unsaved change");
  expect(is_save_enabled(), "SAVE is not ready after a move");
  expect(lv_obj_get_scroll_y(get_column()) == 165, "the move lost the scroll");
  lv_obj_t* name = lv_obj_get_child(lv_obj_get_child(get_edit_row(1, 2), 1), 0);
  expect(std::string(lv_label_get_text(name)).starts_with("Dumbbell reverse"), "the row did not move up");
  expect(lv_color_eq(lv_obj_get_style_text_color(name, LV_PART_MAIN), ui_kit::kColorAccentText),
         "the moved row's name is not in the accent");
  check_page("routine_edit.order");
}

void open_editor_add() {
  open_editor("Routine B");
  const uint32_t rows = lv_obj_get_child_count(lv_obj_get_child(get_section(1), 1));
  scroll_to(lv_obj_get_child(get_section(1), -1));
  tap("Add exercise");
  expect_text("New exercise");
  expect_text("In B");
  check_page("routine_edit.add layer");
  tap("Bench press");
  expect(!is_shown("New exercise"), "the layer is still open");
  expect(lv_obj_get_child_count(lv_obj_get_child(get_section(1), 1)) == rows + 1, "no new row");
  expect_text("Bench press");
  expect_text("Unsaved changes");
  check_page("routine_edit.add row");
  scroll_to(lv_obj_get_child(get_section(1), -1));
  tap("Add exercise");  // for the screenshot
}

void open_editor_type() {
  open_editor("Routine B");
  tap("Type");
  expect_text("Lower");
  tap("Push");
  expect_text("Push");
  expect(!is_shown("Lower"), "the type layer is still open");
  expect_text("Unsaved changes");
  tap("Type");
  check_page("routine_edit.type");
}

void open_editor_discard() {
  open_editor("Routine B");
  const size_t before = count_records("routine");
  add_to_main("Bench press");
  tap_back();
  expect_text("Discard changes?");
  check_page("routine_edit.discard");
  tap("Cancel");
  expect_text("Unsaved changes");
  expect_text("Bench press");
  tap_back();
  tap("Discard");
  expect_text("Rotation");
  expect(count_records("routine") == before, "a discarded change was written");
  // And again, for the screenshot.
  tap("Routine B");
  add_to_main("Bench press");
  tap_back();
}

void open_editor_save() {
  open_editor("Routine B");
  const size_t before = count_records("routine");
  add_to_main("Bench press");
  expect(count_records("routine") == before, "written before SAVE");
  tap("Save");
  expect_text("Rotation");
  expect(count_records("routine") == before + 1, "SAVE did not write one record");
  expect(find_routine("Routine B")->entries.size() == 5, "the new entry is not stored");
}

void open_editor_save_failed() {
  open_editor("Routine B", {.is_journal_full = true});
  add_to_main("Bench press");
  expect(!is_shown("Not saved. Try again"), "the line shows before SAVE");
  tap("Save");
  expect_text("Not saved. Try again");
  expect_text("Unsaved changes");
  expect_text("Bench press");
  expect(is_save_enabled(), "SAVE can't be tried again");
  check_page("routine_edit.save_failed");
}

// The name page: the letters (the first with shift), a tap on the page's empty room, then DONE.
void type_name(const std::string& first, const std::string& rest) {
  WalkSteps steps("routine_edit.new", copy::Language::en);
  steps.tap_key(std::string(ui_kit::kKeyShift)).type(first);
  steps.tap_at(240, 200);  // a gap of the column: the keyboard stays
  steps.type(rest);
  steps.tap_key("Done");
  run_sim_walk(steps.take());
  settle();
}

void open_editor_new() {
  start_sim_finger();
  open_tab({});
  const size_t routines_before = count_records("routine");
  const size_t exercises_before = count_records("exercise");
  tap("Add routine");
  expect_text("Routine name");
  if (has_sim_failure()) return;
  type_name("A", "rms");
  expect_text("Arms");
  expect_text("Unsaved changes");
  expect(!is_save_enabled(), "SAVE is ready with no exercise");
  expect(!is_shown("Delete routine"), "a new routine can be deleted");
  tap("Add exercise");
  tap("New exercise");
  expect_text("Exercise name");
  if (has_sim_failure()) return;
  type_name("D", "ips");
  expect_text("Dips");
  expect_text("3 × 10");
  expect(is_save_enabled(), "SAVE is not ready with an exercise");
  tap("Save");
  expect_text("Rotation");
  expect_text("Arms");
  expect(count_records("routine") == routines_before + 1, "not one new routine record");
  expect(count_records("exercise") == exercises_before + 1, "not one new exercise record");
  // Another, for the screenshot; back asks, as its name is not saved.
  scroll_to(get_add_button());
  tap("Add routine");
  type_name("A", "bs");
  expect_text("Abs");
  expect(!is_save_enabled(), "SAVE is ready with no exercise");
  check_page("routine_edit.new");
}

void open_editor_delete() {
  open_editor("Routine A");
  const size_t routines_before = count_records("routine");
  const size_t rotations_before = count_records("rotation");
  scroll_to_bottom();
  tap("Delete routine");
  expect_text("Delete Routine A? Its sessions stay in your history.");
  check_page("routine_edit.delete confirm");
  tap("Delete");
  expect_text("Rotation");
  expect(!is_shown("Routine A"), "the deleted routine shows");
  expect(!is_shown("Full body · variants A1, A2"), "the deleted routine's row shows");
  expect(count_records("routine") == routines_before + 1 && count_records("rotation") == rotations_before + 1,
         "not one hidden routine and one rotation");
  const auto& state = get_sim_training()->get_state();
  expect(find_routine("Routine A")->is_hidden, "the routine is not hidden");
  expect(state.rotation.routine_ids.size() == 1, "the rotation keeps the deleted routine");
  tap("HOME");
  expect_text("Routine B");
  expect(!is_shown("Routine A"), "HOME offers the deleted routine");
  tap("Other routine");
  expect(!is_shown("Routine A"), "OTHER ROUTINE offers the deleted routine");
  lv_obj_t* top = lv_obj_get_child(lv_screen_active(), -1);
  expect(top != nullptr, "no layer");
  // For the screenshot: ROUTINES without it.
  start_sim_app({.keeps_stores = true});
  tap("ROUTINES");
}

}  // namespace

void add_sim_scenarios_routines(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "routines", open_routines);
  add_sim_scenario(scenarios, "routines.empty_rotation", open_empty_rotation);
  add_sim_scenario(scenarios, "routines.next_day", open_next_day);
  add_sim_scenario(scenarios, "routines.many", open_many);
  add_sim_scenario(scenarios, "routine_edit", open_editor_top);
  add_sim_scenario(scenarios, "routine_edit.bottom", open_editor_bottom);
  add_sim_scenario(scenarios, "routine_edit.order", open_editor_order);
  add_sim_scenario(scenarios, "routine_edit.add", open_editor_add);
  add_sim_scenario(scenarios, "routine_edit.type", open_editor_type);
  add_sim_scenario(scenarios, "routine_edit.discard", open_editor_discard);
  add_sim_scenario(scenarios, "routine_edit.save", open_editor_save);
  add_sim_scenario(scenarios, "routine_edit.save_failed", open_editor_save_failed);
  add_sim_scenario(scenarios, "routine_edit.new", open_editor_new);
  add_sim_scenario(scenarios, "routine_edit.delete", open_editor_delete);
}

}  // namespace sim
