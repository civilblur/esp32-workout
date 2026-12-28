// The entity picker (home_assistant/ui/entity_picker_page.h, EntityPicker.dc.html) over SETTINGS in the real app,
// fetching from demo::DemoHomeAssistant through the app's HaService. No Settings row opens it in plan 6a (6b and 6c
// add them), so each scenario opens it directly. States:
//   picker.list        RUNS: the action entities, segments ALL … BUTTON (the last cut at the frame's edge), no states,
//                      Workout playlist chosen
//   picker.segment     SCENE chosen: the two scenes
//   picker.none        PRESENCE SENSOR: one kind (no segments), None pinned first, states On / Off, the door sensor
//                      left out; Living room presence chosen
//   picker.none_chosen the same with nothing chosen: None marked
//   picker.search      the keyboard docked across the screen, "wo" typed: every kind searched, no segments
//   picker.nomatch     "garage" typed: Nothing matches, CLEAR at the field's end
//   picker.cleared     CLEAR: the field empty again, every row back
//   picker.loading     Home Assistant not answering yet: Loading…
//   picker.failed      Home Assistant unreachable: Can't reach Home Assistant, TRY AGAIN
//   picker.too_large   /api/states over 2 MB: refused without a crash, Too many to list, TRY AGAIN, no search field
//                      (Review Focus 6a)
//   picker.retried     TRY AGAIN after the reply fits again: the rows, the search field back
//   picker.many        100 more scripts: 60 rows, then Search to see more (R33)
//   picker.many_searched  the same, searched: an entity past the 60 found
//   picker.logged_out  no session: Log in to Home Assistant first, LOG IN, no search field
//   picker.log_in      LOG IN: the layer closes, the Home Assistant page opens
//   picker.media       MEDIA PLAYER: ALL / ACTIVE / AVAILABLE, states; ACTIVE chosen: the one playing
//   picker.picked      a row's tap: the layer closes and gives its entity
//   picker.closed      ×: the layer closes, nothing picked
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "copy/copy.h"
#include "demo/demo_home_assistant.h"
#include "home_assistant/model/entity_domains.h"
#include "home_assistant/model/entity_filter.h"
#include "home_assistant/service/ha_service.h"
#include "home_assistant/ui/entity_picker_page.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_main_loop.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "sim_walk_steps.h"
#include "ui_kit/text_case.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

constexpr int64_t kAnswerMs = 2'000;  // every demo reply is in by then

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("entity picker: " + what);
}

void settle(int64_t ms = 20) {
  advance_sim_app(ms);
  lv_obj_update_layout(lv_screen_active());
}

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// What the scenario's picker was given, and gave back.
struct PickerRun {
  std::unique_ptr<home_assistant::EntityPickerSource> source;
  std::optional<std::optional<std::string>> picked;  // on_pick's entity id (inner none: the pinned row)
  bool has_opened_ha_page = false;
};
PickerRun& get_run() {
  static PickerRun run;
  return run;
}

std::string get_words(copy::CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

bool is_presence_sensor(const home_assistant::EntityOption& option) {
  return home_assistant::get_entity_domain(option.entity_id) == "binary_sensor" &&
         (option.device_class == "occupancy" || option.device_class == "presence" || option.device_class == "motion");
}

home_assistant::PickerSpec make_runs_spec() {
  return {.title = get_words(copy::CopyId::ha_runs), .domains = home_assistant::kActionDomains};
}

home_assistant::PickerSpec make_presence_spec() {
  return {.title = get_words(copy::CopyId::ha_presence_sensor),
          .domains = home_assistant::kPresenceDomains,
          .pinned_label = get_words(copy::CopyId::picker_none),
          .keep = is_presence_sensor,
          .shows_states = true};
}

home_assistant::PickerSpec make_media_spec() {
  return {.title = get_words(copy::CopyId::ha_media_player),
          .domains = home_assistant::kMediaPlayerDomains,
          .has_player_state_filter = true,
          .shows_states = true};
}

// SETTINGS, then the picker over it; `before` changes the demo Home Assistant once the app is up.
void open_picker(const AppStart& start, const home_assistant::PickerSpec& spec, std::optional<std::string> selected,
                 int64_t wait_ms = kAnswerMs, const std::function<void(demo::DemoHomeAssistant&)>& before = {}) {
  start_sim_app(start);
  if (before) before(*get_sim_home_assistant());
  tap_sim_text("SETTINGS");
  settle();
  PickerRun& run = get_run();
  run = {};
  run.source = std::make_unique<home_assistant::EntityPickerSource>(*get_sim_ha_service());
  home_assistant::open_entity_picker(
      lv_screen_active(),
      {.source = *run.source,
       .scheduler = SimMainLoop::get(),
       .open_ha_page = [] {
         get_run().has_opened_ha_page = true;
         // The Settings row under the closed layer, at the list's end (CONNECTIONS).
         lv_obj_t* list = lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 1), 0);
         lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
         lv_obj_update_layout(lv_screen_active());
         tap_sim_text("Home Assistant");
       }},
      spec, std::move(selected), [](std::optional<home_assistant::EntityOption> option) {
        get_run().picked = option ? std::optional<std::string>(std::string(option->entity_id)) : std::nullopt;
      });
  settle(wait_ms);
}

// The layer: the screen's last child while it is open.
lv_obj_t* get_layer() {
  lv_obj_t* screen = lv_screen_active();
  const uint32_t count = lv_obj_get_child_count(screen);
  return count == 0 ? nullptr : lv_obj_get_child(screen, static_cast<int32_t>(count) - 1);
}

// A shown label in the layer with this text (as given, or upper case for the upper-case roles).
lv_obj_t* find_in_layer(std::string_view text, lv_obj_t* from = nullptr) {
  lv_obj_t* at = from != nullptr ? from : get_layer();
  if (at == nullptr || lv_obj_has_flag(at, LV_OBJ_FLAG_HIDDEN)) return nullptr;
  if (lv_obj_check_type(at, &lv_label_class)) {
    const std::string_view shown = lv_label_get_text(at);
    if (shown == text || shown == ui_kit::to_upper_latin1(text)) return at;
  }
  for (uint32_t index = 0; index < lv_obj_get_child_count(at); ++index) {
    if (lv_obj_t* found = find_in_layer(text, lv_obj_get_child(at, static_cast<int32_t>(index)))) return found;
  }
  return nullptr;
}

void expect_text(std::string_view text) {
  expect(find_in_layer(text) != nullptr, "no '" + std::string(text) + "' in the layer");
}
void expect_no_text(std::string_view text) {
  expect(find_in_layer(text) == nullptr, "'" + std::string(text) + "' shows in the layer");
}

// A tap on the text's nearest tappable box, in the layer.
void tap_in_layer(std::string_view text) {
  lv_obj_t* at = find_in_layer(text);
  while (at != nullptr && !lv_obj_has_flag(at, LV_OBJ_FLAG_CLICKABLE)) at = lv_obj_get_parent(at);
  if (at == nullptr) {
    expect(false, "nothing to tap at '" + std::string(text) + "'");
    return;
  }
  lv_obj_send_event(at, LV_EVENT_CLICKED, nullptr);
  settle();
}

bool is_keyboard_shown() {
  return app::find_key_centre("q").has_value();
}

// The field's tap shows the keyboard; then the letters, key by key.
void type_search(const std::string& text) {
  tap_in_layer(get_words(copy::CopyId::search));
  expect(is_keyboard_shown(), "the field's tap did not show the keyboard");
  WalkSteps steps("picker.typing", copy::Language::en);
  steps.type(text);
  if (run_sim_walk(steps.take())) settle();
}

void open_list() {
  open_picker({.ha = {.is_logged_in = true}}, make_runs_spec(), "script.workout_playlist");
  expect_text("Runs");
  for (copy::CopyId id : {copy::CopyId::picker_all, copy::CopyId::picker_script, copy::CopyId::picker_scene,
                          copy::CopyId::picker_automation, copy::CopyId::picker_button}) {
    expect_text(get_words(id));
  }
  expect_text("Workout playlist");
  expect_text("script.workout_playlist");
  expect_no_text("Off");  // finding 6: no state on action rows
  expect_no_text("Unknown");
  expect_no_text("None");
  const std::vector<std::string>& lines = get_sim_home_assistant()->get_request_lines();
  expect(!lines.empty() && lines.back() == "GET /api/states", "the picker did not ask for /api/states");
  check_page("picker list");
}

void open_segment() {
  open_list();
  tap_in_layer(get_words(copy::CopyId::picker_scene));
  expect_text("Evening lights");
  expect_text("Workout scene");
  expect_no_text("Workout playlist");
  check_page("picker segment");
}

void open_none() {
  open_picker({.ha = {.is_logged_in = true}}, make_presence_spec(), "binary_sensor.living_room_presence");
  expect_text("Presence sensor");
  expect_text("None");
  expect_text("Living room presence");
  expect_text("On");
  expect_text("Off");
  expect_no_text("Front door");
  expect_no_text(get_words(copy::CopyId::picker_all));
  check_page("picker none");
}

void open_none_chosen() {
  open_picker({.ha = {.is_logged_in = true}}, make_presence_spec(), std::nullopt);
  expect_text("None");
  check_page("picker none chosen");
}

void open_search() {
  open_list();
  type_search("wo");
  expect(is_keyboard_shown(), "the keyboard hid while typing");
  expect_text("Workout playlist");
  expect_text("Workout scene");
  expect_no_text("Evening lights");
  expect_no_text(get_words(copy::CopyId::picker_all));  // finding 8: no segments while typing
  expect_text(get_words(copy::CopyId::picker_clear));
  check_page("picker search");
}

void open_nomatch() {
  open_list();
  type_search("garage");
  expect_text(get_words(copy::CopyId::picker_nothing_matches));
  expect_text(get_words(copy::CopyId::picker_clear));
  expect(is_keyboard_shown(), "the keyboard hid");
  check_page("picker nomatch");
}

void open_cleared() {
  open_nomatch();
  tap_in_layer(get_words(copy::CopyId::picker_clear));
  settle();
  expect_no_text(get_words(copy::CopyId::picker_nothing_matches));
  expect_no_text(get_words(copy::CopyId::picker_clear));
  expect_text("Evening lights");
  expect(is_keyboard_shown(), "CLEAR hid the keyboard");
  check_page("picker cleared");
}

void open_loading() {
  open_picker({.ha = {.is_logged_in = true}}, make_runs_spec(), std::nullopt, 100,
              [](demo::DemoHomeAssistant& ha) { ha.reply_delay_ms = 600'000; });  // not in when the shot is taken
  expect_text(get_words(copy::CopyId::picker_loading));
  expect_no_text("Workout playlist");
  check_page("picker loading");
}

void open_failed() {
  open_picker({.ha = {.is_logged_in = true, .is_reachable = false}}, make_runs_spec(), std::nullopt);
  expect_text(get_words(copy::CopyId::ha_cant_reach));
  expect_text(get_words(copy::CopyId::try_again));
  check_page("picker failed");
}

void open_too_large() {
  open_picker({.ha = {.is_logged_in = true}}, make_runs_spec(), std::nullopt, kAnswerMs,
              [](demo::DemoHomeAssistant& ha) { ha.has_huge_states = true; });
  expect_text(get_words(copy::CopyId::picker_too_many));
  expect_no_text(get_words(copy::CopyId::ha_cant_reach));
  expect_text(get_words(copy::CopyId::try_again));
  expect_no_text("Workout playlist");
  expect_no_text(get_words(copy::CopyId::search));  // nothing loaded to search
  check_page("picker too large");
}

void open_retried() {
  open_too_large();
  get_sim_home_assistant()->has_huge_states = false;
  tap_in_layer(get_words(copy::CopyId::try_again));
  settle(kAnswerMs);
  expect_text("Workout playlist");
  expect_no_text(get_words(copy::CopyId::try_again));
  expect_text(get_words(copy::CopyId::search));
  check_page("picker retried");
}

// The rows part scrolled to its end, where `last` is: shown inside the rows part.
void scroll_rows_to(std::string_view last) {
  lv_obj_t* label = find_in_layer(last);
  lv_obj_t* rows = label != nullptr ? lv_obj_get_parent(label) : nullptr;
  while (rows != nullptr && !lv_obj_has_flag(rows, LV_OBJ_FLAG_SCROLLABLE)) rows = lv_obj_get_parent(rows);
  if (rows == nullptr) {
    expect(false, "no '" + std::string(last) + "' in a rows part");
    return;
  }
  lv_obj_scroll_to_y(rows, lv_obj_get_scroll_y(rows) + lv_obj_get_scroll_bottom(rows), LV_ANIM_OFF);
  settle();
  lv_area_t shown;
  lv_area_t part;
  lv_obj_get_coords(label, &shown);
  lv_obj_get_coords(rows, &part);
  expect(shown.y1 >= part.y1 && shown.y2 <= part.y2, "'" + std::string(last) + "' is not in view at the end");
}

void open_many() {
  open_picker({.ha = {.is_logged_in = true}}, make_runs_spec(), std::nullopt, kAnswerMs,
              [](demo::DemoHomeAssistant& ha) { ha.extra_scripts = 100; });
  expect_text("Script 001");
  scroll_rows_to(get_words(copy::CopyId::picker_search_for_more));
  expect_text("Script 057");  // the 60th row
  expect_no_text("Script 058");
  expect_no_text("Workout playlist");  // past the 60 rows (R33)
  check_page("picker many");
}

void open_many_searched() {
  open_picker({.ha = {.is_logged_in = true}}, make_runs_spec(), std::nullopt, kAnswerMs,
              [](demo::DemoHomeAssistant& ha) { ha.extra_scripts = 100; });
  type_search("workout");
  expect_text("Workout playlist");  // search covers every option held
  expect_no_text(get_words(copy::CopyId::picker_search_for_more));
  check_page("picker many searched");
}

void open_logged_out() {
  open_picker({}, make_runs_spec(), std::nullopt);
  expect_text(get_words(copy::CopyId::picker_log_in_first));
  expect_text(get_words(copy::CopyId::ha_log_in));
  expect_no_text(get_words(copy::CopyId::search));
  check_page("picker logged out");
}

void open_log_in() {
  open_logged_out();
  tap_in_layer(get_words(copy::CopyId::ha_log_in));
  settle();
  expect(get_run().has_opened_ha_page, "LOG IN did not ask for the Home Assistant page");
  expect(!get_run().picked.has_value(), "LOG IN picked something");
  expect(app::find_label_centre(get_words(copy::CopyId::ha_find)).has_value(), "no Home Assistant page");
  check_page("picker log in");
}

void open_media() {
  open_picker({.ha = {.is_logged_in = true}}, make_media_spec(), "media_player.living_room");
  expect_text(get_words(copy::CopyId::picker_active));
  expect_text(get_words(copy::CopyId::picker_available));
  expect_text("Playing");
  tap_in_layer(get_words(copy::CopyId::picker_active));
  expect_text("Living room speaker");
  expect_no_text("Kitchen");
  check_page("picker media");
}

void open_picked() {
  open_list();
  tap_in_layer("Shuffle playlist");
  settle();
  expect(get_run().picked == std::optional<std::optional<std::string>>(std::string("script.shuffle_playlist")),
         "the row did not give its entity");
  expect(!app::find_label_centre("Shuffle playlist").has_value(), "the layer is still open");
  check_page("picker picked");
}

void open_closed() {
  open_list();
  // The header's × : the frame's first child is the header, its last child the close target.
  lv_obj_t* frame = lv_obj_get_child(get_layer(), 0);
  lv_obj_t* header = lv_obj_get_child(frame, 0);
  lv_obj_send_event(lv_obj_get_child(header, -1), LV_EVENT_CLICKED, nullptr);
  settle();
  expect(!get_run().picked.has_value(), "× picked something");
  expect(!app::find_label_centre("Workout playlist").has_value(), "the layer is still open");
  check_page("picker closed");
}

}  // namespace

void add_sim_scenarios_entity_picker(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "picker.list", open_list);
  add_sim_scenario(scenarios, "picker.segment", open_segment);
  add_sim_scenario(scenarios, "picker.none", open_none);
  add_sim_scenario(scenarios, "picker.none_chosen", open_none_chosen);
  add_sim_scenario(scenarios, "picker.search", open_search);
  add_sim_scenario(scenarios, "picker.nomatch", open_nomatch);
  add_sim_scenario(scenarios, "picker.cleared", open_cleared);
  add_sim_scenario(scenarios, "picker.loading", open_loading);
  add_sim_scenario(scenarios, "picker.failed", open_failed);
  add_sim_scenario(scenarios, "picker.too_large", open_too_large);
  add_sim_scenario(scenarios, "picker.retried", open_retried);
  add_sim_scenario(scenarios, "picker.many", open_many);
  add_sim_scenario(scenarios, "picker.many_searched", open_many_searched);
  add_sim_scenario(scenarios, "picker.logged_out", open_logged_out);
  add_sim_scenario(scenarios, "picker.log_in", open_log_in);
  add_sim_scenario(scenarios, "picker.media", open_media);
  add_sim_scenario(scenarios, "picker.picked", open_picked);
  add_sim_scenario(scenarios, "picker.closed", open_closed);
}

}  // namespace sim
