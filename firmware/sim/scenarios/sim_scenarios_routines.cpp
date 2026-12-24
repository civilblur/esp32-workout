// ROUTINES (routines/ui/routines_page.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   routines                 the rotation, Routine A and B with when each was last done, ADD ROUTINE
//   routines.empty_rotation  no rotation: the rows alone
//   routines.next_day        a day on with the tab open: the days are counted again
#include <string>

#include "app/find_label.h"
#include "journal/model/seed_records.h"
#include "lvgl.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"
#include "sim_app.h"
#include "sim_display.h"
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

}  // namespace

void add_sim_scenarios_routines(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "routines", open_routines);
  add_sim_scenario(scenarios, "routines.empty_rotation", open_empty_rotation);
  add_sim_scenario(scenarios, "routines.next_day", open_next_day);
}

}  // namespace sim
