// ROUTINES (routines/ui/routines_page.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   routines                 the rotation, Routine A and B with when each was last done, ADD ROUTINE
//   routines.empty_rotation  no rotation: the rows alone
//   routines.next_day        a day on with the tab open: the days are counted again
//   routines.many            five routines: a finger drags the list to the last one, a tap opens it, back and a rebuild
//                            keep it there
// The routine editor (routines/ui/routine_edit_page.h), from ROUTINES' rows:
//   routine_edit             Routine B's top: name, type, the exercises and the variant block's row
//   routine_edit.bottom      scrolled: VARIANTS, ADD VARIANT, DELETE ROUTINE
//   routine_edit.order       REORDER on (Done): every row's drag handle; a swipe still scrolls; the reverse raises
//                            dragged up over the variant block and dropped: SAVE ready, Unsaved changes
//   routine_edit.drag        a long press lifts Shoulder press, dragged down past the block: the finger still down
//   routine_edit.drag_scroll Deadlifts held at the bottom edge: the page scrolls by itself, the drop lands it last
//   routine_edit.drag_variant a B1 row held at the bottom edge: the scroll stops at B1's end, the row lands last in B1
//   routine_edit.drag_cancel an input reset mid-drag: the row slides back, nothing changes; a new drag still works
//   routine_edit.reorder_one a variant of one exercise: no drag handle on its row, its value on the others' edge
//   routine_edit.add         the ADD EXERCISE layer; a tap adds a row
//   routine_edit.type        the type layer
//   routine_edit.discard     back after a change asks: CANCEL keeps it, DISCARD writes nothing
//   routine_edit.save        SAVE writes one record and leaves
//   routine_edit.save_failed a full journal: the page and its change stay, and it says so
//   routine_edit.new         ADD ROUTINE: the name page first; NEW EXERCISE; an empty routine can't be saved
//   routine_edit.delete      Routine A deleted: out of ROUTINES, the rotation and HOME
// The exercise editor (exercises/ui/exercise_edit_page.h), from Routine B's shoulder press row:
//   exercise_edit            the top: title and figures, sets/reps/rest, the rows; a long note ends in "…"
//   exercise_edit.bottom     scrolled: the secondary toggles, REMOVE FROM and DELETE EXERCISE
//   exercise_edit.primary    Primary group: Chest picked, the figures and the toggles follow
//   exercise_edit.equipment  the handle and equipment layers: a barbell has no handle row
//   exercise_edit.note       the note page: three lines above the pinned keyboard
//   exercise_edit.howto      How to (5 steps, the how-to icon) opens the how-to layer; × back to the page, the row
//   exercise_edit.delete     DELETE EXERCISE, SAVE: hidden, its sets kept, out of HOME's session
//   exercise_edit.new        NEW EXERCISE: the name, this page on it, back to its row
//   exercise_edit.long_names a routine's and an exercise's longest names are cut
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "app/find_label.h"
#include "demo/memory_journal_files.h"
#include "exercises/model/exercise_record.h"
#include "exercises/model/seed_exercises.h"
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
#include "ui_kit/icons.h"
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

// The page: the status bar, the header, the refused save's line, the column (its sections). The exercise editor has no
// such line: there the column is the third child, and clickable (to be scrolled from anywhere) as the line is not.
lv_obj_t* get_header() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_column() {
  lv_obj_t* third = lv_obj_get_child(lv_screen_active(), 2);
  return lv_obj_has_flag(third, LV_OBJ_FLAG_CLICKABLE) ? third : lv_obj_get_child(lv_screen_active(), 3);
}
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
// In the open ADD EXERCISE layer: scrolled to the exercise, then the tap.
void pick_in_layer(std::string_view exercise) {
  lv_obj_t* body = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), -1), 0), 1);
  lv_obj_t* list = lv_obj_get_child(body, 0);
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_t* row = lv_obj_get_child(list, static_cast<int32_t>(index));
    scroll_to(row);
    if (is_shown(exercise)) break;
  }
  tap(exercise);
}

void add_to_main(std::string_view exercise) {
  scroll_to(lv_obj_get_child(get_section(1), -1));
  tap("Add exercise");
  pick_in_layer(exercise);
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

// A main-list row's drag handle in reorder mode: the target at the row's end.
lv_obj_t* get_handle(int32_t row) { return lv_obj_get_child(get_edit_row(1, row), -1); }

lv_point_t get_centre(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  return {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
}

std::string get_row_name(int32_t row) {
  lv_obj_t* name = lv_obj_get_child(lv_obj_get_child(get_edit_row(1, row), 1), 0);
  return lv_label_get_text(name);
}

void run_step(const SimStep& step) {
  run_sim_walk(std::span<const SimStep>(&step, 1));
  settle();
}

void tap_obj(lv_obj_t* obj) {
  const lv_area_t area = get_area(obj);
  SimStep step;
  step.tap_at = {{(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2}};
  run_sim_walk(std::span<const SimStep>(&step, 1));
  settle();
}

// REORDER on, scrolled to the mockup's place (the five rows and ADD EXERCISE): every row shows its value and a drag
// handle, the button reads Done.
void open_reorder() {
  open_editor("Routine B");
  tap("Reorder");
  scroll_column_to(165);
  expect_text("Done");
  expect(!is_shown("Reorder"), "the button does not read Done");
  expect(is_shown("3 × 8") && is_shown("B1 or B2"), "the values are gone in reorder mode");
  for (int32_t row = 0; row < 5; ++row) {
    const lv_area_t handle = get_area(get_handle(row));
    expect(handle.x2 == 459 && handle.x2 - handle.x1 + 1 == ui_kit::kMinTouchPx, "a row has no drag handle at its end");
  }
  // A variant's rows too (under its header row), each within its own variant.
  const lv_area_t variant_handle = get_area(lv_obj_get_child(get_edit_row(2, 1), -1));
  expect(variant_handle.x2 - variant_handle.x1 + 1 == ui_kit::kMinTouchPx, "a variant's row has no drag handle");
}

void open_editor_order() {
  open_reorder();
  // A swipe over a row's body scrolls the page and lifts nothing.
  const lv_point_t body = get_centre(get_edit_row(1, 1));
  run_step({.drag = std::array<int32_t, 4>{body.x - 100, body.y, body.x - 100, body.y - 60}, .wait_ms = 1000});
  expect(lv_obj_get_scroll_y(get_column()) > 165, "a swipe over a row did not scroll the page");
  expect(get_row_name(1) == "Shoulder press" && !is_shown("Unsaved changes"), "a swipe moved a row");
  scroll_column_to(165);
  check_page("routine_edit.order handles");
  // The reverse raises' handle dragged up one row, over the variant block, and released.
  const lv_point_t handle = get_centre(get_handle(3));
  run_step({.drag = std::array<int32_t, 4>{handle.x, handle.y, handle.x, handle.y - 56}, .wait_ms = 500});
  expect(get_row_name(2).starts_with("Dumbbell reverse"), "the row did not land one up");
  expect(is_shown("Unsaved changes"), "a drop is no unsaved change");
  expect(is_save_enabled(), "SAVE is not ready after a drop");
  // SAVE is the one filled button; DONE is a plain one: separator outline, no fill.
  lv_obj_t* done = lv_obj_get_child(lv_obj_get_child(get_section(1), 0), 1);
  expect(lv_obj_get_style_bg_opa(get_save_button(), LV_PART_MAIN) == LV_OPA_COVER, "SAVE is not filled");
  expect(lv_obj_get_style_bg_opa(done, LV_PART_MAIN) == LV_OPA_TRANSP &&
             lv_color_eq(lv_obj_get_style_border_color(done, LV_PART_MAIN), ui_kit::kColorSeparator),
         "DONE is not a plain button");
  expect(lv_obj_get_scroll_y(get_column()) == 165, "the drop lost the scroll");
  lv_obj_t* name = lv_obj_get_child(lv_obj_get_child(get_edit_row(1, 2), 1), 0);
  expect(lv_color_eq(lv_obj_get_style_text_color(name, LV_PART_MAIN), ui_kit::kColorLabel),
         "the dropped row's name is not in the text colour");
  check_page("routine_edit.order");
}

// Shoulder press lifted by a long press on its name and dragged down past the variant block, the finger still down:
// the block slid up, the gap under it (the mockup's drag state).
void open_editor_drag() {
  open_reorder();
  check_page("routine_edit.drag handles");
  run_step({.drag = std::array<int32_t, 4>{0, 0, 0, 44}, .drag_text = "Shoulder press", .is_long_press = true,
            .is_held = true});
  lv_obj_t* lifted = lv_obj_get_child(lv_obj_get_child(get_section(1), 1), -1);  // drawn last, over the others
  expect(lv_obj_has_state(lifted, LV_STATE_USER_1), "the row is not lifted");
  expect(get_area(lifted).y1 == get_area(get_edit_row(1, 0)).y2 + 1 + 44, "the lifted row does not follow the finger");
  const lv_area_t block = get_area(get_edit_row(1, 1));  // the variant block, in slot 1 now
  expect(block.y1 == get_area(get_edit_row(1, 0)).y2 + 1, "the variant block did not slide up into the gap");
  expect(!is_shown("Unsaved changes"), "a lifted row changed the draft");
}

// A row's name in a row of the VARIANTS list (under the variants' header rows).
std::string get_variant_row_name(int32_t row) {
  return lv_label_get_text(lv_obj_get_child(lv_obj_get_child(get_edit_row(2, row), 1), 0));
}

// B1's first row's handle held at the page's bottom edge: the page scrolls by itself only until B1's last row shows
// (B2 shares the list but not the drag), the row stops at B1's last slot; the release lands it last in B1.
void open_editor_drag_variant() {
  open_editor("Routine B");
  tap("Reorder");
  // B1's rows are VARIANTS' rows 1 to 3 (row 0 its header); its first row's top 380 px down the screen.
  scroll_column_to(lv_obj_get_scroll_y(get_column()) + get_area(get_edit_row(2, 1)).y1 - 380);
  const std::string first = get_variant_row_name(1);
  const std::string second = get_variant_row_name(2);
  const lv_point_t handle = get_centre(lv_obj_get_child(get_edit_row(2, 1), -1));
  run_step({.drag = std::array<int32_t, 4>{handle.x, handle.y, handle.x, 470}, .is_held = true, .wait_ms = 1500});
  // B1's last slot ends where B2's header starts. Mid-drag the lifted row is the list's last child, so B2's header is
  // child 3 (B1's header, its two other rows, then B2's).
  const lv_area_t b2_header = get_area(get_edit_row(2, 3));
  expect(b2_header.y1 <= 480, "the page stopped before B1's last row showed");
  expect(b2_header.y1 >= 480 - ui_kit::kTapSlopPx, "the page scrolled on past B1's end, into B2");
  run_step({.is_release = true, .wait_ms = 500});
  expect(get_variant_row_name(3) == first, "the row did not land last in B1");
  expect(get_variant_row_name(1) == second, "B1's others did not move up");
  expect(is_shown("Unsaved changes"), "a drop in a variant is no unsaved change");
  check_page("routine_edit.drag_variant");
}

// A row lifted and moved, then the input device reset (lv_indev_reset: LV_EVENT_INDEV_RESET, no release): the row
// slides back, the others close the gap, the draft is unchanged.
void open_editor_drag_cancel() {
  open_reorder();
  const lv_point_t handle = get_centre(get_handle(1));
  run_step({.drag = std::array<int32_t, 4>{handle.x, handle.y, handle.x, handle.y + 60}, .is_held = true,
            .run = [] { lv_indev_reset(nullptr, nullptr); }, .wait_ms = 500});
  run_step({.is_release = true, .wait_ms = 300});
  expect(get_row_name(1) == "Shoulder press" && get_row_name(0) == "Deadlifts", "a cancelled drag moved a row");
  expect(!is_shown("Unsaved changes"), "a cancelled drag changed the draft");
  lv_obj_t* list = lv_obj_get_child(get_section(1), 1);
  for (uint32_t index = 0; index < lv_obj_get_child_count(list); ++index) {
    lv_obj_t* row = lv_obj_get_child(list, static_cast<int32_t>(index));
    expect(!lv_obj_has_state(row, LV_STATE_USER_1), "a row is still lifted");
    expect(lv_obj_get_style_translate_y(row, LV_PART_MAIN) == 0, "a row is still moved");
  }
  // A new drag still works: the list's guard was freed.
  const lv_point_t again = get_centre(get_handle(0));
  run_step({.drag = std::array<int32_t, 4>{again.x, again.y, again.x, again.y + 56}, .wait_ms = 500});
  expect(get_row_name(1) == "Deadlifts", "a drag after the cancel did not move the row");
  check_page("routine_edit.drag_cancel");
}

// A variant of one exercise: its row gets no drag handle (nowhere to go); the lists of two or more still do.
void open_editor_reorder_one() {
  open_editor("Routine B");
  scroll_to_bottom();
  tap("Add variant");
  scroll_to_bottom();
  tap("Add to B3");
  pick_in_layer("Bench press");
  scroll_column_to(0);
  tap("Reorder");
  scroll_to_bottom();
  lv_obj_t* list = lv_obj_get_child(get_section(2), 1);
  lv_obj_t* only = lv_obj_get_child(list, -1);  // B3's one row
  expect(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(only, 1), 0)) == std::string("Bench press"),
         "B3's row is not the last of the list");
  // Its end is an empty slot as wide as a handle: no handle, the value on the other rows' edge.
  lv_obj_t* end = lv_obj_get_child(only, -1);
  expect(lv_obj_get_child_count(end) == 0, "a list of one row has a drag handle");
  lv_obj_t* b2_row = get_edit_row(2, 5);
  const lv_area_t b2 = get_area(lv_obj_get_child(b2_row, -1));
  expect(b2.x2 - b2.x1 + 1 == ui_kit::kMinTouchPx && lv_obj_get_child_count(lv_obj_get_child(b2_row, -1)) == 1,
         "B2's rows lost their drag handles");
  const int32_t value_x2 = get_area(lv_obj_get_child(only, -2)).x2;
  const int32_t b2_value_x2 = get_area(lv_obj_get_child(b2_row, -2)).x2;
  expect(value_x2 == b2_value_x2, "the one row's value ends at x " + std::to_string(value_x2) + ", the others' at " +
                                      std::to_string(b2_value_x2));
  check_page("routine_edit.reorder_one");
}

// Deadlifts' handle dragged to the page's bottom edge and held: the page scrolls by itself until the main list's end
// shows, the row reaches the last slot; the release drops it there.
void open_editor_drag_scroll() {
  open_editor("Routine B");
  tap("Reorder");
  scroll_column_to(0);
  const lv_point_t handle = get_centre(get_handle(0));
  run_step({.drag = std::array<int32_t, 4>{handle.x, handle.y, handle.x, 470}, .is_held = true, .wait_ms = 1500});
  const int32_t scrolled = lv_obj_get_scroll_y(get_column());
  expect(scrolled > 0, "the page did not scroll by itself near its bottom edge");
  expect(get_area(lv_obj_get_child(get_section(1), 1)).y2 <= 479, "the page stopped before the list's end showed");
  run_step({.is_release = true, .wait_ms = 500});
  expect(get_row_name(4) == "Deadlifts", "Deadlifts did not land in the last slot");
  expect(get_row_name(0) == "Shoulder press", "the others did not move up");
  expect(lv_obj_get_scroll_y(get_column()) == scrolled, "the drop lost the scroll");
  expect(is_shown("Unsaved changes"), "a drop is no unsaved change");
  check_page("routine_edit.drag_scroll");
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

// A journal that takes nothing: SAVE says why, not "Try again".
void open_editor_read_only() {
  open_editor("Routine B", {.is_journal_read_only = true});
  add_to_main("Bench press");
  tap("Save");
  expect_text("Newer log version. Nothing is saved");
  expect(!is_shown("Not saved. Try again"), "'Try again' shows");
  check_page("routine_edit.read_only");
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
  expect_text("In Arms");  // the exercise editor, on the new exercise
  tap_back();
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
  // Routine B is all that is left, and it is the bar's own: no OTHER ROUTINE to open.
  expect(find_sim_tap_target(ui_kit::kIconExpandMore) == nullptr, "OTHER ROUTINE offers the deleted routine");
  // For the screenshot: ROUTINES without it.
  start_sim_app({.keeps_stores = true});
  tap("ROUTINES");
}

// ---- The exercise editor ----

// Its column: the title, the two sections, the two buttons.
lv_obj_t* get_page_column() { return lv_obj_get_child(lv_screen_active(), 2); }
lv_obj_t* get_title_figures() { return lv_obj_get_child(lv_obj_get_child(get_page_column(), 0), 1); }
lv_obj_t* get_step_row(int32_t row) {
  return lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(get_page_column(), 1), 1), row);
}
lv_obj_t* get_step_button(int32_t row, int32_t which) {
  return lv_obj_get_child(lv_obj_get_child(get_step_row(row), -1), which);
}
lv_obj_t* get_link_list() { return lv_obj_get_child(lv_obj_get_child(get_page_column(), 2), 1); }
lv_obj_t* get_grid() { return lv_obj_get_child(lv_obj_get_child(get_page_column(), 2), 3); }

// The toggle with these words; null when the grid has none.
lv_obj_t* find_toggle(const std::string& words) {
  for (uint32_t index = 0; index < lv_obj_get_child_count(get_grid()); ++index) {
    lv_obj_t* toggle = lv_obj_get_child(get_grid(), static_cast<int32_t>(index));
    if (words == lv_label_get_text(lv_obj_get_child(toggle, 0))) return toggle;
  }
  return nullptr;
}

bool is_toggle_on(const std::string& words) {
  lv_obj_t* toggle = find_toggle(words);
  return toggle != nullptr && lv_obj_has_state(toggle, LV_STATE_CHECKED);
}

std::vector<uint32_t> read_pixels(lv_obj_t* obj) {
  lv_refr_now(nullptr);
  const lv_area_t area = get_area(obj);
  std::vector<uint32_t> pixels;
  for (int32_t y = area.y1; y <= area.y2; ++y) {
    for (int32_t x = area.x1; x <= area.x2; ++x) pixels.push_back(read_sim_pixel(x, y).value_or(0));
  }
  return pixels;
}

const exercises::Exercise* find_exercise(std::string_view name) {
  for (const exercises::Exercise& exercise : get_sim_training()->get_state().exercises) {
    if (exercise.name == name) return &exercise;
  }
  return nullptr;
}

exercises::Exercise get_seed_press() {
  for (const exercises::Exercise& seed : exercises::make_seed_exercises()) {
    if (seed.name == "Shoulder press") return seed;
  }
  return {};
}

journal::Record make_exercise_record(const exercises::Exercise& exercise) {
  journal::Record record;
  record.id = exercise.id;
  record.kind = journal::RecordKind::exercise;
  record.changed_at_ms = 1;
  record.data = exercises::encode_exercise_data(exercise);
  return record;
}

const std::string kLongNote =
    "Elbows under the wrists. Press straight up, two seconds down. Keep the ribs low and the back still on the bench.";

AppStart with_long_note() {
  exercises::Exercise press = get_seed_press();
  press.note = kLongNote;
  return {.extra_records = {make_exercise_record(press)}};
}

// A row of IN EVERY ROUTINE, scrolled into view and tapped.
void tap_link(int32_t row) {
  lv_obj_t* link = lv_obj_get_child(get_link_list(), row);
  scroll_to(link);
  tap_obj(link);
}
// Their places in the list, for a dumbbell exercise.
constexpr int32_t kNameRow = 0, kEquipmentRow = 1, kHandleRow = 2, kPrimaryRow = 3, kNoteRow = 4, kHowToRow = 5;

void open_press(const AppStart& start = {}) {
  open_editor("Routine B", start);
  tap("Shoulder press");
}

void open_exercise_edit() {
  open_press(with_long_note());
  for (const char* text : {"Routine B", "Shoulder press", "In Routine B", "Sets", "Reps", "Rest", "1:30"}) {
    expect_text(text);
  }
  scroll_to(lv_obj_get_child(get_link_list(), -1));
  for (const char* text : {"In every routine", "Name", "Equipment", "Dumbbell", "Handle", "Default handle",
                           "Primary group", "Shoulders", "Note", "How to", "5 steps"}) {
    expect_text(text);
  }
  scroll_column_to(0);
  expect(!is_shown("Save"), "the exercise editor has a SAVE of its own");
  if (has_sim_failure()) return;
  for (int32_t row = 0; row < 3; ++row) {
    expect(get_area(get_step_row(row)).x1 == 20, "a stepper row does not start at x 20");
    for (const int32_t button : {0, 2}) {
      expect(get_area(get_step_button(row, button)).x1 == get_area(get_step_button(0, button)).x1,
             "the steppers are not on one column");
    }
  }
  for (uint32_t row = 0; row < lv_obj_get_child_count(get_link_list()); ++row) {
    expect(get_area(lv_obj_get_child(get_link_list(), static_cast<int32_t>(row))).x1 == 20,
           "a row does not start at x 20");
  }
  lv_obj_t* note = lv_obj_get_child(lv_obj_get_child(get_link_list(), kNoteRow), 1);
  expect(ui_kit::is_cut(note) && std::string(lv_label_get_text(note)).ends_with("…"), "the long note is not cut");

  // A step changes the draft alone, in place; back shows it in the routine editor.
  const size_t before = count_records("routine");
  lv_obj_t* more = get_step_button(0, 2);
  lv_obj_send_event(more, LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  expect(get_step_button(0, 2) == more, "a step built the page again");
  tap_back();
  expect_text("4 × 10");
  expect_text("Unsaved changes");
  expect(count_records("routine") == before, "written before SAVE");
  tap("Shoulder press");
  lv_obj_send_event(get_step_button(0, 0), LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  check_page("exercise_edit");
}

void open_exercise_edit_bottom() {
  open_press();
  scroll_to_bottom();
  for (const char* text : {"Secondary groups", "Remove from Routine B", "Delete exercise"}) expect_text(text);
  if (has_sim_failure()) return;
  expect(lv_obj_get_child_count(get_grid()) == 11, "not 11 toggles");
  expect(is_toggle_on("Triceps") && !is_toggle_on("Chest"), "the secondary groups are not the press's");
  expect(find_toggle("Shoulders") == nullptr, "the primary group has a toggle");
  const lv_area_t first = get_area(lv_obj_get_child(get_grid(), 0));
  const lv_area_t fourth = get_area(lv_obj_get_child(get_grid(), 3));
  const lv_area_t fifth = get_area(lv_obj_get_child(get_grid(), 4));
  expect(first.x1 == 20 && fourth.x2 == 459 && fourth.y1 == first.y1 && fifth.x1 == 20 && fifth.y1 > first.y2,
         "the toggles are not four to a row");
  expect(lv_area_get_height(&first) == 44, "a toggle is not 44 px tall");
  if (has_sim_failure()) return;

  // A toggle on: the title's figures follow.
  scroll_column_to(0);
  const std::vector<uint32_t> before = read_pixels(get_title_figures());
  scroll_to_bottom();
  tap_obj(find_toggle("Chest"));
  expect(is_toggle_on("Chest"), "Chest did not turn on");
  scroll_column_to(0);
  expect(read_pixels(get_title_figures()) != before, "the figures do not show the new secondary group");
  scroll_to_bottom();
  tap_obj(find_toggle("Chest"));
  expect(!is_toggle_on("Chest"), "Chest did not turn off");

  // REMOVE FROM takes the entry out of the routine, not the exercise.
  tap("Remove from Routine B");
  expect_text("Unsaved changes");
  expect(!is_shown("Shoulder press"), "the removed entry shows");
  expect(!find_exercise("Shoulder press")->is_hidden, "REMOVE FROM deleted the exercise");
  tap_back();
  tap("Discard");
  tap("Routine B");
  tap("Shoulder press");
  scroll_to_bottom();
  check_page("exercise_edit.bottom");
}

void open_exercise_edit_primary() {
  open_press();
  const std::vector<uint32_t> before = read_pixels(get_title_figures());
  tap_link(kPrimaryRow);
  for (const char* text : {"Chest", "Back", "Shoulders"}) expect_text(text);
  // The layer: its frame's body holds the list.
  lv_obj_t* body = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), -1), 0), 1);
  expect(lv_obj_get_child_count(lv_obj_get_child(body, 0)) == 12, "the layer has not 12 groups");
  check_page("exercise_edit.primary layer");
  tap("Chest");
  // Closed: hidden at once, deleted on a later pass.
  expect(lv_obj_has_flag(lv_obj_get_child(lv_screen_active(), -1), LV_OBJ_FLAG_HIDDEN), "the layer is still open");
  if (has_sim_failure()) return;
  scroll_column_to(0);
  expect(read_pixels(get_title_figures()) != before, "the title's figures did not change");
  expect(find_toggle("Chest") == nullptr, "the primary group keeps a toggle");
  expect(find_toggle("Shoulders") != nullptr && !is_toggle_on("Shoulders"), "no Shoulders toggle, off");
  check_page("exercise_edit.primary page");
  tap_link(kPrimaryRow);  // for the screenshot
}

void open_exercise_edit_equipment() {
  open_press();
  tap_link(kHandleRow);
  expect_text("Dumbbell handle");
  tap("Dumbbell handle");
  expect_text("Dumbbell handle");
  expect(!is_shown("Default handle"), "the picked handle is not the row's value");
  tap_link(kEquipmentRow);
  for (const char* text : {"Barbell", "Bodyweight", "Machine"}) expect_text(text);
  check_page("exercise_edit.equipment layer");
  tap("Barbell");
  expect_text("Barbell");
  expect(!is_shown("Handle") && !is_shown("Dumbbell handle"), "a barbell has a handle row");
  tap_link(kEquipmentRow);
  tap("Dumbbell");
  expect_text("Default handle");
  tap_link(kHandleRow);  // for the screenshot
}

void open_exercise_edit_note() {
  open_press(with_long_note());
  tap_link(kNoteRow);
  expect_text("Done");
  if (has_sim_failure()) return;
  // The page: the status bar, the header, the column (label, field), the keyboard.
  lv_obj_t* field = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 2), 1);
  lv_obj_t* keyboard = lv_obj_get_child(lv_screen_active(), -1);
  expect(lv_obj_get_height(field) == 86, "the note's field is not three lines");
  expect(get_area(field).y2 < get_area(keyboard).y1, "the field reaches under the keyboard");
  check_page("exercise_edit.note");
  // DONE, with a shorter text: the row shows it whole.
  lv_textarea_set_text(ui_kit::get_text_field_textarea(field), "Slow.");
  WalkSteps done("exercise_edit.note", copy::Language::en);
  done.tap_key("Done");
  run_sim_walk(done.take());
  settle();
  expect_text("Slow.");
  tap_link(kNameRow);
  expect_text("Exercise name");
  tap_back();
  scroll_column_to(0);
  expect_text("Shoulder press");
  // For the screenshot: the long note again, typed over.
  tap_link(kNoteRow);
  field = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 2), 1);
  lv_textarea_set_text(ui_kit::get_text_field_textarea(field), kLongNote.c_str());
  settle();
}

void open_exercise_edit_delete() {
  open_press();
  const journal::RecordId id = get_seed_press().id;
  const auto count_logged = [&id] {
    const auto& sets = get_sim_training()->get_state().sets;
    return std::ranges::count_if(sets, [&id](const auto& set) { return set.exercise_id == id && !set.is_hidden; });
  };
  const auto logged = count_logged();
  expect(logged > 0, "the press has no logged sets");
  scroll_to_bottom();
  tap("Delete exercise");
  expect_text("Delete Shoulder press? Its logged sets stay in your history.");
  check_page("exercise_edit.delete confirm");
  tap("Cancel");
  expect_text("Delete exercise");
  tap("Delete exercise");
  tap("Delete");
  expect_text("Unsaved changes");
  expect(!is_shown("Shoulder press"), "the deleted exercise has a row");
  expect(!find_exercise("Shoulder press")->is_hidden, "hidden before SAVE");
  check_page("exercise_edit.delete editor");
  tap("Save");
  expect_text("Rotation");
  expect(find_exercise("Shoulder press")->is_hidden, "the exercise is not hidden");
  expect(count_logged() == logged, "the delete touched logged sets");
  tap("HOME");
  tap("Routine B");
  expect_text("Deadlifts");
  expect(!is_shown("Shoulder press"), "the session offers the deleted exercise");
}

void open_exercise_edit_new() {
  open_editor("Routine B");
  add_to_main("New exercise");
  expect_text("Exercise name");
  if (has_sim_failure()) return;
  type_name("C", "url");
  expect_text("Curl");
  expect_text("In Routine B");
  expect_text("1:30");
  check_page("exercise_edit.new page");
  tap_back();
  expect_text("Curl");
  expect_text("3 × 10");
  expect_text("Unsaved changes");
  if (has_sim_failure()) return;
  scroll_to(lv_obj_get_child(get_section(1), -1));
  check_page("exercise_edit.new");
}

void open_exercise_edit_how_to() {
  open_press(with_long_note());
  lv_obj_t* row = lv_obj_get_child(get_link_list(), kHowToRow);
  scroll_to(row);
  expect_text("5 steps");
  // It ends in the how-to icon, not a chevron.
  expect(app::find_label_centre(ui_kit::kIconHowTo).has_value(), "the How to row has no how-to icon");
  if (has_sim_failure()) return;
  check_page("exercise_edit.howto row");
  const size_t before = count_records("exercise");
  tap_link(kHowToRow);
  expect_text("How to · Shoulder press");
  expect_text("Steps");
  expect_text(kLongNote);
  tap(ui_kit::kIconClose);
  expect(!is_shown("How to · Shoulder press"), "the how-to layer stays after ×");
  expect_text("5 steps");
  expect(count_records("exercise") == before, "reading the steps wrote a record");
}

void open_exercise_edit_long_names() {
  exercises::Exercise press = get_seed_press();
  press.name = "Seated single arm shoulder press machine";
  routines::Routine routine = routines::make_seed_routines().at(1);
  routine.name = "Wednesday upper body and core strength B";
  journal::Record record;
  record.id = routine.id;
  record.kind = journal::RecordKind::routine;
  record.changed_at_ms = 1;
  record.data = routines::encode_routine_data(routine);
  start_sim_finger();
  open_tab({.extra_records = {make_exercise_record(press), record}});
  // The names are cut on screen, so the rows are found by their places: the second routine, its second exercise.
  lv_obj_send_event(lv_obj_get_child(get_rows(), 1), LV_EVENT_CLICKED, nullptr);
  settle();
  expect_text("Save");
  if (has_sim_failure()) return;
  lv_obj_send_event(get_edit_row(1, 1), LV_EVENT_CLICKED, nullptr);
  settle();
  const lv_area_t back = get_area(lv_obj_get_child(get_header(), 0));
  expect(back.x2 <= 459, "the routine's name runs out of the header");
  check_page("exercise_edit.long_names top");
  scroll_to_bottom();
  expect_text("Delete exercise");
  check_page("exercise_edit.long_names bottom");
  scroll_column_to(0);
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
  add_sim_scenario(scenarios, "routine_edit.drag", open_editor_drag);
  add_sim_scenario(scenarios, "routine_edit.drag_scroll", open_editor_drag_scroll);
  add_sim_scenario(scenarios, "routine_edit.drag_variant", open_editor_drag_variant);
  add_sim_scenario(scenarios, "routine_edit.drag_cancel", open_editor_drag_cancel);
  add_sim_scenario(scenarios, "routine_edit.reorder_one", open_editor_reorder_one);
  add_sim_scenario(scenarios, "routine_edit.add", open_editor_add);
  add_sim_scenario(scenarios, "routine_edit.type", open_editor_type);
  add_sim_scenario(scenarios, "routine_edit.discard", open_editor_discard);
  add_sim_scenario(scenarios, "routine_edit.save", open_editor_save);
  add_sim_scenario(scenarios, "routine_edit.save_failed", open_editor_save_failed);
  add_sim_scenario(scenarios, "routine_edit.read_only", open_editor_read_only);
  add_sim_scenario(scenarios, "routine_edit.new", open_editor_new);
  add_sim_scenario(scenarios, "routine_edit.delete", open_editor_delete);
  add_sim_scenario(scenarios, "exercise_edit", open_exercise_edit);
  add_sim_scenario(scenarios, "exercise_edit.bottom", open_exercise_edit_bottom);
  add_sim_scenario(scenarios, "exercise_edit.primary", open_exercise_edit_primary);
  add_sim_scenario(scenarios, "exercise_edit.equipment", open_exercise_edit_equipment);
  add_sim_scenario(scenarios, "exercise_edit.note", open_exercise_edit_note);
  add_sim_scenario(scenarios, "exercise_edit.howto", open_exercise_edit_how_to);
  add_sim_scenario(scenarios, "exercise_edit.delete", open_exercise_edit_delete);
  add_sim_scenario(scenarios, "exercise_edit.new", open_exercise_edit_new);
  add_sim_scenario(scenarios, "exercise_edit.long_names", open_exercise_edit_long_names);
}

}  // namespace sim
