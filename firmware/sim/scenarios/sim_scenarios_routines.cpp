// ROUTINES (routines/ui/routines_page.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   routines                 the rotation, Routine A and B with when each was last done, ADD ROUTINE
//   routines.empty_rotation  no rotation: the rows alone
//   routines.next_day        a day on with the tab open: the days are counted again
//   routines.many            five routines: a finger drags the list to the last one, and a rebuild keeps it there
#include <array>
#include <cstdint>
#include <string>

#include "app/find_label.h"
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
    expect(!lv_obj_has_flag(row, LV_OBJ_FLAG_CLICKABLE), "a row takes a tap with no editor");
  }
  expect(get_area(get_add_button()).x2 == 459, "ADD ROUTINE does not end at x 459");
  expect(!lv_obj_has_flag(get_add_button(), LV_OBJ_FLAG_CLICKABLE), "ADD ROUTINE takes a tap with no editor");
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
  expect(lv_indev_search_obj(lv_screen_active(), &centre) == get_list(), "something covers the last row");
  const int32_t scroll = lv_obj_get_scroll_y(get_list());
  SimStep tap;  // the rows take no tap until there is an editor: nothing moves
  tap.tap_at = {{centre.x, centre.y}};
  run_sim_walk(std::span<const SimStep>(&tap, 1));
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "a tap moved the list");
  check_tab("routines.many");

  // A new day builds the tab again, where it was.
  advance_sim_app(24 * 60 * 60 * 1000);
  settle();
  expect_text("4 days ago · A1");
  expect(lv_obj_get_scroll_y(get_list()) == scroll, "the rebuild lost the scroll");
}

}  // namespace

void add_sim_scenarios_routines(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "routines", open_routines);
  add_sim_scenario(scenarios, "routines.empty_rotation", open_empty_rotation);
  add_sim_scenario(scenarios, "routines.next_day", open_next_day);
  add_sim_scenario(scenarios, "routines.many", open_many);
}

}  // namespace sim
