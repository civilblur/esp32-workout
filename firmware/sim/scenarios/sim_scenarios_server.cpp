// Settings → Server (sync/ui/server_page.h) in the real app, talking to demo::DemoSyncServer (code 042917):
//   settings.server_row    the row under Wi-Fi, its value right-aligned at 459, changing in place
//   server.not_paired      no address: Not set, Not paired, PAIR
//   server.paired          the address, Synced 09:41, UNPAIR
//   server.rejected        the server takes the token back: PAIR and why, in place, under an open confirm
//   server.unpair_confirm  UNPAIR asks; CANCEL keeps, the action forgets the token
//   server.address         the keyboard up, SAVE off for "nas/x"; a status change keeps the typed text
//   server.address_saved   an address typed and saved: the Server page shows it, PAIR opens the code
//   pairing                three digits typed (each key the one the serial `type` finds)
//   pairing.wrong          a wrong code
//   pairing.no_server      no server: SET ADDRESS in the header
//   pairing.done           PAIR, the address, the code: paired, then synced
//   server.pull_shows      what a pull brings shows on ROUTINES and STATS when it ends
//   server.pull_big        STATS through a pull of four pages: built once for it, and a press held across it taps
#include <array>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_sync_server.h"
#include "exercises/model/exercise.h"
#include "history/service/training_store.h"
#include "journal/port/journal_writer.h"
#include "lvgl.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"
#include "session/model/session_record.h"
#include "sim_app.h"
#include "shared/port/kv_store.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "sim_walk_steps.h"
#include "ui_kit/roles.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

constexpr int64_t kFirstSyncMs = 10'000;  // the demo journal's first cycle (sim_scenarios_home.cpp)
constexpr const char* kAddress = "192.168.8.178:8787";

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("server: " + what);
}

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }
void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

void settle(int64_t ms = 20) {
  advance_sim_app(ms);
  lv_obj_update_layout(lv_screen_active());
}

void tap(std::string_view text) {
  if (tap_sim_text(text)) settle();
}

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

lv_obj_t* get_child(lv_obj_t* obj, int32_t index) { return lv_obj_get_child(obj, index); }

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// The header's back: the first child of the screen's second.
void tap_back() {
  lv_obj_send_event(get_child(get_child(lv_screen_active(), 1), 0), LV_EVENT_CLICKED, nullptr);
  settle();
}

void open_settings(const AppStart& start) {
  start_sim_app(start);
  tap("SETTINGS");
  lv_obj_t* list = get_child(get_child(lv_screen_active(), 1), 0);
  lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
  settle();
}

void open_server(const AppStart& start) {
  open_settings(start);
  tap("Server");
  expect_text("Address");
  expect_text("Status");
}

lv_obj_t* find_keyboard() {
  lv_obj_t* screen = lv_screen_active();
  for (uint32_t index = 0; index < lv_obj_get_child_count(screen); ++index) {
    lv_obj_t* child = get_child(screen, static_cast<int32_t>(index));
    if (lv_obj_check_type(child, &lv_buttonmatrix_class)) return child;
  }
  return nullptr;
}

// The address page's field: the column's first child.
std::string get_typed() {
  return lv_textarea_get_text(ui_kit::get_text_field_textarea(get_child(get_child(lv_screen_active(), 2), 0)));
}

bool walk(WalkSteps& steps) {
  if (!run_sim_walk(steps.take())) return false;
  settle();
  return true;
}

// The number pad: the screen's last child holds it; rows of 3, the last one's first cell empty.
lv_obj_t* get_pad() { return get_child(get_child(lv_screen_active(), -1), 0); }

lv_obj_t* get_key(char digit) {
  const int32_t at = digit == '0' ? 10 : digit - '1';
  return get_child(get_child(get_pad(), at / 3), at % 3);
}

// Each digit's key is the one the serial `type` finds (app::find_key_centre), then it is tapped.
void type_code(std::string_view digits) {
  for (const char digit : digits) {
    lv_obj_t* key = get_key(digit);
    expect(lv_obj_has_flag(key, LV_OBJ_FLAG_CLICKABLE), "a pad key takes no tap");
    const auto found = app::find_key_centre(std::string_view(&digit, 1));
    lv_area_t area;
    lv_obj_get_coords(key, &area);
    expect(found && found->x == (area.x1 + area.x2) / 2 && found->y == (area.y1 + area.y2) / 2,
           std::string("find_key_centre misses the pad's ") + digit);
    lv_obj_send_event(key, LV_EVENT_CLICKED, nullptr);
  }
  settle();
}

// The message is one line, between the boxes and the pad, and nothing is under the pad.
void check_pairing_layout(const char* message) {
  check_page("pairing");
  const auto centre = app::find_label_centre(message);
  if (!centre) return expect(false, std::string("no message '") + message + "'");
  lv_obj_t* column = get_child(lv_screen_active(), 2);
  lv_obj_t* label = get_child(column, 2);
  expect(lv_obj_get_height(label) == ui_kit::line_box(ui_kit::Role::body), "the message is not one line");
  const lv_area_t at = get_area(label);
  const lv_area_t pad = get_area(get_pad());
  expect(at.x2 <= 459, "the message runs past x 459");
  expect(at.y2 < pad.y1, "the message reaches the pad");
  expect(pad.x1 == 20 && pad.x2 == 459 && pad.y2 == 463,
         "the pad is at x " + std::to_string(pad.x1) + " to " + std::to_string(pad.x2) + ", ends at y " +
             std::to_string(pad.y2));
}

void open_server_row() {
  open_settings({.sync = {.is_paired = true}});  // the first cycle is still sending the demo journal
  expect_no_text("Synced 09:41");
  // CONNECTIONS is the fourth section; the list holds, per section, its header, its rows' block and its notice.
  const auto check_rows = [] {
    lv_obj_t* list = get_child(get_child(lv_screen_active(), 1), 0);
    lv_obj_t* block = get_child(list, 3 * 3 + 1);
    expect(lv_obj_get_child_count(block) == 3, "CONNECTIONS has no three rows");
    if (lv_obj_get_child_count(block) != 3) return;
    lv_obj_t* wifi = get_child(block, 0);
    lv_obj_t* server = get_child(block, 2);  // after Home Assistant
    expect(get_area(get_child(server, -1)).x2 == 459, "the Server row's chevron does not end at x 459");
    expect(get_area(get_child(server, 1)).x2 == get_area(get_child(wifi, 1)).x2,
           "the Server value is not right-aligned as Wi-Fi's");
  };
  check_rows();
  const uint32_t screens = ui_kit::count_screens_made();
  settle(kFirstSyncMs);
  expect_text("Synced 09:41");
  expect(ui_kit::count_screens_made() == screens, "the tab was built again for a status change");
  check_rows();
  check_page("settings server row");
}

void open_not_paired() {
  open_server({});
  expect_text("Not set");
  expect_text("Not paired");
  expect_text("Pair");
  expect_no_text("Unpair");
  expect_text("NOT PAIRED");
  check_page("server not paired");
}

void open_paired() {
  open_server({.sync = {.is_paired = true}});
  settle(kFirstSyncMs);
  expect_text(kAddress);
  expect_text("Synced 09:41");
  expect_text("Unpair");
  expect_no_text("Pair");
  expect_text("SYNCED");
  check_page("server paired");
}

// The confirm's action: in the screen's last child, over the page's own UNPAIR.
void tap_confirm_action() {
  lv_obj_t* confirm = get_child(lv_screen_active(), -1);
  std::vector<lv_obj_t*> open{confirm};
  while (!open.empty()) {
    lv_obj_t* at = open.back();
    open.pop_back();
    if (lv_obj_check_type(at, &lv_label_class) && std::string_view(lv_label_get_text(at)) == "UNPAIR") {
      while (!lv_obj_has_flag(at, LV_OBJ_FLAG_CLICKABLE)) at = lv_obj_get_parent(at);
      lv_obj_send_event(at, LV_EVENT_CLICKED, nullptr);
      return settle();
    }
    for (uint32_t index = 0; index < lv_obj_get_child_count(at); ++index) {
      open.push_back(get_child(at, static_cast<int32_t>(index)));
    }
  }
  expect(false, "the confirm has no UNPAIR");
}

void open_unpair_confirm() {
  open_server({.sync = {.is_paired = true}});
  settle(kFirstSyncMs);
  tap("Unpair");
  expect_text("Unpair this screen? Changes not yet sent stay on it.");
  tap("Cancel");
  expect_no_text("Cancel");
  expect(get_sim_stores().sync->get_values().contains("token"), "CANCEL unpaired");
  tap("Unpair");
  tap_confirm_action();
  expect(!get_sim_stores().sync->get_values().contains("token"), "the token is still stored");
  expect(get_sim_stores().sync->get_values().contains("server"), "unpairing forgot the address");
  expect_text("Not paired");
  expect_text("Pair");
  expect_no_text("Unpair");
  expect_text(kAddress);
  // The shot: the question.
  open_server({.sync = {.is_paired = true}});
  settle(kFirstSyncMs);
  tap("Unpair");
}

void save_a_routine() {
  routines::Routine routine = routines::make_seed_routines().front();
  routine.name = "Pull day";
  journal::Record record;
  record.id = routine.id;
  record.kind = journal::RecordKind::routine;
  record.changed_at_ms = 1;
  record.data = routines::encode_routine_data(routine);
  get_sim_training()->save({record}, [](shared::Result<void> saved) { expect(saved.has_value(), "not saved"); });
}

void open_rejected() {
  open_server({.sync = {.is_paired = true}});
  settle(kFirstSyncMs);
  tap("Unpair");
  const uint32_t screens = ui_kit::count_screens_made();
  get_sim_sync_server()->revoke();
  save_a_routine();
  settle(30'000);  // the outbox check: 401
  expect(ui_kit::count_screens_made() == screens, "the page was built again for a status change");
  expect_text("Cancel");  // the question stays
  expect_text("Not paired");
  tap("Cancel");
  expect_text("Pair");
  expect_no_text("Unpair");
  expect_text("The server no longer accepts this screen. Pair it again.");
  check_page("server rejected");
}

void open_address() {
  open_server({});
  tap("Address");
  expect_text("Server address");
  expect_text("192.168.1.20:8787");  // the hint
  lv_obj_t* keyboard = find_keyboard();
  if (keyboard == nullptr) return expect(false, "no keyboard");
  expect(!ui_kit::is_return_key_enabled(keyboard), "SAVE is ready with no address");
  WalkSteps steps("server.address", copy::Language::en);
  steps.type("nas");
  if (!walk(steps)) return;
  expect(ui_kit::is_return_key_enabled(keyboard), "SAVE is off for 'nas'");
  WalkSteps path("server.address", copy::Language::en);
  path.tap("123").type("/").tap("ABC").type("x");
  if (!walk(path)) return;
  expect(!ui_kit::is_return_key_enabled(keyboard), "SAVE is ready for 'nas/x'");
  // The waiting count changes under the page: the typed text stays.
  save_a_routine();
  settle(31'000);
  expect(get_typed() == "nas/x", "the field holds '" + get_typed() + "'");
  check_page("server address");
}

void open_address_saved() {
  open_server({});
  tap("Address");
  WalkSteps steps("server.address_saved", copy::Language::en);
  steps.tap("123").type("192.168.1.20").tap_key("Save");
  if (!walk(steps)) return;
  expect_text("192.168.1.20:8787");
  expect_text("Not paired");
  expect(find_keyboard() == nullptr, "SAVE did not leave the address page");
  // Back from the Server page, in again, and on to the code.
  tap_back();
  expect_no_text("Address");
  tap("Server");
  tap("Pair");
  expect_text("Pair with the server");
  tap_back();
  expect_text("192.168.1.20:8787");
  check_page("server address saved");
}

void open_typing() {
  open_server({.sync = {.has_address = true}});
  tap("Pair");
  expect_text("Pair with the server");
  expect_text("Pairing code");
  type_code("417");
  expect_no_text("Set address");
  check_pairing_layout("Find it in the web app under Settings");
}

void open_wrong() {
  open_server({.sync = {.has_address = true}});
  tap("Pair");
  type_code("111111");
  expect_text("Pairing\xE2\x80\xA6");
  expect(!lv_obj_has_flag(get_key('1'), LV_OBJ_FLAG_CLICKABLE), "the pad takes taps while pairing");
  settle(400);
  expect_text("Wrong code. Get a new one in the web app");
  type_code("3");  // starts again
  expect_text("Find it in the web app under Settings");
  type_code("11111");
  settle(400);
  check_pairing_layout("Wrong code. Get a new one in the web app");
}

void open_no_server() {
  open_server({.sync = {.is_reachable = false, .has_address = true}});
  tap("Pair");
  type_code("042917");
  settle(400);
  expect_text("Server not found on this network");
  expect_text("Set address");
  tap("Set address");
  expect_text("Server address");
  expect(get_typed() == kAddress, "the field holds '" + get_typed() + "'");
  tap_back();
  expect_text("Pair with the server");
  expect_no_text("Set address");
  type_code("042917");
  settle(400);
  check_pairing_layout("Server not found on this network");
}

void open_done() {
  open_server({.sync = {.is_acked = true}});
  tap("Pair");  // no address yet: it is asked first
  expect_text("Server address");
  WalkSteps steps("pairing.done", copy::Language::en);
  steps.type("nas").tap_key("Save");
  if (!walk(steps)) return;
  expect_text("Pair with the server");
  type_code("042917");
  settle(350);  // the pairing's reply; the first cycle's is 300 ms further
  expect_text("Address");
  expect_text("nas:8787");
  expect_text("Paired");
  expect_text("Unpair");
  settle(kFirstSyncMs);
  expect_text("Synced 09:41");
  expect_text("SYNCED");
  for (const std::string& line : get_sim_app_log()) {
    expect(line.find("042917") == std::string::npos, "the log holds the code");
  }
  check_page("pairing done");
}

journal::Record make_web_record(std::string_view id, journal::RecordKind kind, std::string data) {
  journal::Record record;
  record.id = *journal::RecordId::parse_hex(id);
  record.kind = kind;
  record.changed_at_ms = 1798106400000;
  record.data = std::move(data);
  return record;
}

// A routine and a session of one set, made in the web app.
void add_web_training() {
  routines::Routine routine = routines::make_seed_routines().front();
  routine.name = "Web day";
  get_sim_sync_server()->add_web_record(make_web_record(
      "11111111111111111111111111110001", journal::RecordKind::routine, routines::encode_routine_data(routine)));
  session::Session session;
  session.id = *journal::RecordId::parse_hex("11111111111111111111111111110002");
  session.routine_id = routine.id;
  session.started_at_ms = 1798106400000 - 86'400'000;
  session.day = {2026, 12, 23};
  get_sim_sync_server()->add_web_record(make_web_record("11111111111111111111111111110002",
                                                        journal::RecordKind::session,
                                                        session::encode_session_data(session)));
  session::LoggedSet set;
  set.session_id = session.id;
  set.exercise_id = routines::get_session_items(routine, 0).front().entry.exercise_id;
  set.weight_g = 8'000;
  set.reps = 10;
  set.logged_at_ms = session.started_at_ms;
  get_sim_sync_server()->add_web_record(make_web_record("11111111111111111111111111110003", journal::RecordKind::set,
                                                        session::encode_set_data(set)));
}

// Paired, the first cycle failed: its retry, 30 s on and before the minute's tick, brings the web app's records.
void open_tab_before_a_pull(const char* tab) {
  start_sim_app({.history = AppStart::History::none, .sync = {.is_paired = true, .is_reachable = false}});
  tap(tab);
}

void pull_web_training() {
  add_web_training();
  get_sim_sync_server()->is_reachable = true;
  settle(31'000);
}

void open_pull_shows() {
  open_tab_before_a_pull("STATS");
  expect_text("Log a session to see stats here");
  pull_web_training();
  expect_no_text("Log a session to see stats here");
  const routines::Routine first = routines::make_seed_routines().front();
  const journal::RecordId id = routines::get_session_items(first, 0).front().entry.exercise_id;
  const exercises::Exercise* exercise = get_sim_training()->get_state().find_exercise(id);
  if (exercise == nullptr) return expect(false, "no exercise of the pulled set");
  expect_text(exercise->name);
  open_tab_before_a_pull("ROUTINES");
  expect_no_text("Web day");
  pull_web_training();
  expect_text("Web day");
  check_tab_layout("server pull shows layout");
}

// The web app's sessions of routine B on the ten days up to yesterday, the oldest first: the last page's are newer than
// the demo's last session, so what STATS shows changes to the end of the pull.
void add_web_history(int32_t session_count, int32_t sets_each) {
  const routines::Routine routine = routines::make_seed_routines().at(1);
  const journal::RecordId exercise = routines::get_session_items(routine, 0).front().entry.exercise_id;
  int32_t number = 0;
  const auto next_id = [&number] {
    const std::string digits = std::to_string(++number);
    return "2222222222222222222222222" + std::string(7 - digits.size(), '0') + digits;
  };
  for (int32_t at = 0; at < session_count; ++at) {
    session::Session session;
    session.id = *journal::RecordId::parse_hex(next_id());
    session.routine_id = routine.id;
    session.started_at_ms = 1798106400000 - (session_count - at) * 86'400'000LL;
    session.day = {2026, 12, 24 - session_count + at};
    get_sim_sync_server()->add_web_record(make_web_record(
        session.id.to_hex(), journal::RecordKind::session, session::encode_session_data(session)));
    for (int32_t set_number = 1; set_number <= sets_each; ++set_number) {
      session::LoggedSet set;
      set.session_id = session.id;
      set.exercise_id = exercise;
      set.set_number = set_number;
      set.weight_g = 90'000;
      set.reps = 5;
      set.logged_at_ms = session.started_at_ms;
      get_sim_sync_server()->add_web_record(
          make_web_record(next_id(), journal::RecordKind::set, session::encode_set_data(set)));
    }
  }
}

size_t count_pulls() {
  size_t count = 0;
  for (const std::string& line : get_sim_sync_server()->get_request_lines()) {
    count += line.starts_with("GET /api/v1/changes") ? 1 : 0;
  }
  return count;
}

void open_pull_big() {
  start_sim_app({.sync = {.is_paired = true, .is_reachable = false, .is_acked = true}});
  tap("STATS");
  // The tab's builds: each one's first child.
  static int32_t builds;
  builds = 0;
  lv_obj_t* content = get_child(lv_screen_active(), 1);
  lv_obj_add_event_cb(
      content,
      [](lv_event_t* e) {
        // The event comes from deeper down too.
        auto* child = static_cast<lv_obj_t*>(lv_event_get_param(e));
        if (lv_obj_get_parent(child) == lv_event_get_current_target(e) && lv_obj_get_index(child) == 0) ++builds;
      },
      LV_EVENT_CHILD_CREATED, nullptr);
  add_web_history(10, 32);  // 330 records after the 22 seeds: four pages
  get_sim_sync_server()->is_reachable = true;
  get_sim_sync_server()->reply_delay_ms = 1'500;  // room for a finger between two pages
  for (int32_t step = 0; step < 2'000 && count_pulls() < 2; ++step) settle(20);
  expect(count_pulls() == 2, "the pull's second page was not asked for");
  // A finger down on 4W with the first page stored, held while the second comes, and up with the pull still going.
  const auto at = app::find_label_centre("4W");
  if (!at) return expect(false, "no 4W");
  SimStep press{.drag_text = "4W", .wait_ms = 1'500};
  press.drag = std::array<int32_t, 4>{0, 0, 0, 0};
  press.is_held = true;
  SimStep release{.wait_ms = 100};
  release.is_release = true;
  const std::vector<SimStep> steps{press, release};
  if (!run_sim_walk(steps)) return;
  expect(count_pulls() == 3, "the finger did not lift between the second page and the end: " +
                                 std::to_string(count_pulls()));
  settle(kFirstSyncMs);
  expect(count_pulls() == 4, "not four pages: " + std::to_string(count_pulls()));
  const shared::Result<std::string> range = get_sim_app_store()->read_string("stats_range");
  expect(range && *range == "4w", "the press held across the pull did not tap");
  // One for the tap, one for the whole pull.
  expect(builds == 2, "STATS was built " + std::to_string(builds) + " times");
  check_tab_layout("server pull big layout");
}

}  // namespace

void add_sim_scenarios_server(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "settings.server_row", open_server_row);
  add_sim_scenario(scenarios, "server.not_paired", open_not_paired);
  add_sim_scenario(scenarios, "server.paired", open_paired);
  add_sim_scenario(scenarios, "server.rejected", open_rejected);
  add_sim_scenario(scenarios, "server.unpair_confirm", open_unpair_confirm);
  add_sim_scenario(scenarios, "server.address", open_address);
  add_sim_scenario(scenarios, "server.address_saved", open_address_saved);
  add_sim_scenario(scenarios, "pairing", open_typing);
  add_sim_scenario(scenarios, "pairing.wrong", open_wrong);
  add_sim_scenario(scenarios, "pairing.no_server", open_no_server);
  add_sim_scenario(scenarios, "pairing.done", open_done);
  add_sim_scenario(scenarios, "server.pull_shows", open_pull_shows);
  add_sim_scenario(scenarios, "server.pull_big", open_pull_big);
}

}  // namespace sim
