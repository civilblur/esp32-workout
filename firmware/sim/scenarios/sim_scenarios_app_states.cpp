// The states of the app itself, not of one feature:
//   app_states   the safe start (after 3 crashes in a row): the real app started in safe mode shows the one screen,
//                "The screen restarted several times", "Your settings are saved." and the button "Start again"; no
//                Wi-Fi is started (the demo radio stays untouched), and every store is read-only: a write through the
//                app's KV store or the training store answers unsupported, and "Start again" leaves the stores as they were
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "demo/demo_wifi_radio.h"
#include "demo/memory_journal_files.h"
#include "history/service/training_store.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"

namespace sim {
namespace {

// What the memory stores hold, as one text.
std::string read_sim_stores() {
  const SimStores stores = get_sim_stores();
  std::string held = std::string(stores.app->is_empty() ? "app empty" : "app written") +
                     (stores.clock->is_empty() ? ", clock empty" : ", clock written") + ", network " +
                     stores.network->read_string("wifi").value_or("none");
  for (const std::string& name : stores.journal->list_files().value_or(std::vector<std::string>{})) {
    held += ", " + name + " " + stores.journal->read_file(name).value_or("unreadable");
  }
  return held;
}

void check_safe_start_stores() {
  const demo::DemoWifiRadio* radio = get_sim_radio();
  if (radio->get_scan_count() != 0 || radio->get_join_count() != 0) {
    return set_sim_scenario_failed("app_states: the safe start used the Wi-Fi radio");
  }
  const std::string before = read_sim_stores();
  if (get_sim_app_store()->write_string("key", "value").error_or(shared::Error::busy) != shared::Error::unsupported) {
    set_sim_scenario_failed("app_states: the safe start's KV store took a write");
  }
  history::TrainingStore& training = *get_sim_training();
  if (training.get_state().sets.empty()) set_sim_scenario_failed("app_states: the safe start loaded no history");
  const auto& routine = training.get_state().routines.front();
  std::optional<shared::Error> answer;
  training.log_set({.routine_id = routine.id, .variant_index = 0, .exercise_id = routine.entries.front().exercise_id},
                   {0, true}, [&answer](auto result) {
                     if (!result) answer = result.error();
                   });
  advance_sim_app(100);
  if (answer != shared::Error::unsupported) set_sim_scenario_failed("app_states: the safe start logged a set");
  if (!tap_sim_text(copy::get_copy(copy::CopyId::safe_start_retry, copy::Language::en))) return;
  advance_sim_app(100);
  if (read_sim_stores() != before) set_sim_scenario_failed("app_states: the safe start changed a store");
}

void open_safe_start() {
  start_sim_app({.is_safe_start = true});
  for (const copy::CopyId id : {copy::CopyId::safe_start, copy::CopyId::safe_start_detail, copy::CopyId::safe_start_retry}) {
    const std::string text(copy::get_copy(id, copy::Language::en));
    if (!app::find_label_centre(text)) set_sim_scenario_failed("app_states: the safe start shows no '" + text + "'");
  }
  check_page_layout("safe start layout");
  // The can't-join layout: the title at x 20, the button 440 wide from x 20 to 460.
  lv_obj_update_layout(lv_screen_active());
  const auto title = app::find_label_centre(std::string(copy::get_copy(copy::CopyId::safe_start, copy::Language::en)));
  const auto retry = app::find_label_centre(std::string(copy::get_copy(copy::CopyId::safe_start_retry, copy::Language::en)));
  if (!title || !retry) return;
  lv_area_t title_area{};
  const lv_obj_t* shown = lv_screen_active();
  // The title's label: the deepest object under its centre that is a label.
  for (bool is_found = false; !is_found;) {
    is_found = true;
    for (uint32_t index = 0; index < lv_obj_get_child_count(shown); ++index) {
      lv_area_t area;
      lv_obj_t* child = lv_obj_get_child(shown, static_cast<int32_t>(index));
      lv_obj_get_coords(child, &area);
      if (title->x >= area.x1 && title->x <= area.x2 && title->y >= area.y1 && title->y <= area.y2) {
        shown = child;
        title_area = area;
        is_found = false;
        break;
      }
    }
  }
  lv_point_t at;
  if (title_area.x1 != 20) set_sim_scenario_failed("app_states: the title starts at x " + std::to_string(title_area.x1) + ", not 20");
  at = *retry;
  lv_obj_t* button = lv_indev_search_obj(lv_screen_active(), &at);
  while (button != nullptr && !lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE)) button = lv_obj_get_parent(button);
  if (button == nullptr) return set_sim_scenario_failed("app_states: no button under 'Start again'");
  lv_area_t button_area;
  lv_obj_get_coords(button, &button_area);
  if (button_area.x1 != 20 || lv_area_get_width(&button_area) != 440) {
    set_sim_scenario_failed("app_states: the retry button is not 440 wide from x 20");
  }
  check_safe_start_stores();
}

}  // namespace

void add_sim_scenarios_app_states(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "app_states", open_safe_start);
}

}  // namespace sim
