// The session screen (session/ui/session_screen.h) in the real app on the demo journal, opened from HOME:
//   session             Routine B · B1 from HOME's split bar: the list, the form, the variant tags; B2 and back
//   session.rest        one set logged: the rest counts down, +1 MIN makes it longer and HOME and back keeps that
//   session.rest_synced the web app's +1 MIN pulled in (a rest change): the countdown grows by a minute on the next
//                       tick; +1 MIN on top of it adds one more; the web's minute taken back takes only its own
//   session.live_before_pull  the server's live message before its pull: the readout shows the server's rest
//   session.follow      another device's set pulled in: the selection moves to what comes next, without a tap
//   session.rest_over   past the rest: the time over it, no +1 MIN
//   session.menu        the split button's menu (over +1 MIN whole) and UNDO
//   session.double_tap  two taps on LOG log one set, also with HOME and back between them
//   session.busy_variant  while the first LOG is being written the variant tags are off and a tap changes nothing
//   session.journal_unavailable  a journal that can't be read: LOG off from the start, the storage line
//   session.journal_read_only    the same under a running session: the rest and a one-line storage line above LOG
//   session.other_write  SETTINGS' write still in flight as the session opens: LOG comes back when it ends
//   session.other_write_tap  the write starts after the screen is drawn: a tap on LOG then greys it
//   session.full        a full journal: the refusal, the form's values kept
//   session.ended       2 h after the last set the screen starts again
//   session.long_name   a name of two lines during a rest (Routine A · A2)
//   session.dumbbell        WEIGHT: the dumbbell layer for 8 kg; USE puts 7.25 in the form
//   session.dumbbell_short  too few 0.5 kg plates
//   session.dumbbell_heavy      39 kg: a side longer than the sleeve, narrowed; USE stays inside the layer
//   session.dumbbell_no_handle  too few handles
//   session.dumbbell_bare       ENTERED's - down to the handle alone: no plates, the handle bracket under the grip
//   session.dumbbell_more       ENTERED's + at 8 kg takes 8.25 (no plate moves, + then grey: the plates make no more);
//                               - to 7.25 and + back to 8.25: only the drawing redraws while the 0.5 goes on; a fast
//                               run of taps ends exact (at rest)
//   session.dumbbell_more_mid   the same, 220 ms into the last run: the 0.5 sliding on, the collar outside it
//   session.dumbbell_less       ENTERED's - at 8 kg: 7.25 kg, exact, no USE (at rest)
//   session.dumbbell_less_mid   the same, 60 ms in: the 0.5 coming off, fading, the collar outside it
//   session.dumbbell_swap_mid   + at 3.25 kg: the 0.5s off, then the 2.5 on; 60 ms in, the 0.5s coming off
//   session.dumbbell_swap_on_mid  the same, 220 ms in: the 2.5 going on
//   session.dumbbell_close_mid  × 100 ms into a run: the layer goes, the run with it, the form keeps 7.25
//   session.howto           the how-to button: HOW TO · SHOULDER PRESS, the picture, NOTE beside it, STEPS under it;
//                           × closes
//   session.howto_no_note   no note: no NOTE, STEPS beside the picture
//   session.howto_scroll    the longest note and 600 bytes of steps: the body scrolled to its end, the 2 px thumb
//   session.howto_no_steps  a note and no steps: "No steps yet. Add them in the web app."
//   session.howto_long_name  the exercise's longest name: the layer's title on two lines
//   session.howto_no_picture  an exercise without a picture: its muscle icon
//   session.hidden_exercise   a deleted exercise has no row
#include <cctype>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_sync_server.h"
#include "demo/demo_ws_client.h"
#include "exercises/model/exercise_record.h"
#include "exercises/model/seed_exercises.h"
#include "history/service/training_store.h"
#include "journal/port/journal_writer.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"
#include "session/model/session_record.h"
#include "settings/model/settings_rules.h"
#include "lvgl.h"
#include "src/widgets/span/lv_span_private.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_finger.h"
#include "sim_layout_check.h"
#include "sim_main_loop.h"
#include "sim_scenarios.h"
#include "sim_text_check.h"
#include "ui_kit/dumbbell_motion.h"
#include "ui_kit/icons.h"
#include "ui_kit/layout_tags.h"
#include "ui_kit/text_case.h"
#include "ui_kit/tokens.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("session: " + what);
}

void expect_text(std::string_view text) { expect(is_shown(text), "no '" + std::string(text) + "'"); }
void expect_no_text(std::string_view text) { expect(!is_shown(text), "'" + std::string(text) + "' shows"); }

lv_obj_t* get_child(lv_obj_t* obj, std::initializer_list<int32_t> path) {
  for (const int32_t index : path) obj = lv_obj_get_child(obj, index);
  return obj;
}

// The screen is one page: the bar, the body with its two panes, the media bar.
lv_obj_t* get_page() { return lv_obj_get_child(lv_screen_active(), 0); }
lv_obj_t* get_list() { return get_child(get_page(), {1, 0, 0}); }
lv_obj_t* get_form() { return get_child(get_page(), {1, 0, 1}); }
lv_obj_t* get_top() { return lv_obj_get_child(get_form(), 0); }
lv_obj_t* get_foot() { return lv_obj_get_child(get_form(), 1); }
lv_obj_t* get_title() { return get_child(get_top(), {0}); }
lv_obj_t* get_rest_time() { return get_child(get_foot(), {0, 0, 0}); }
lv_obj_t* get_rest_line() { return get_child(get_foot(), {0, 1}); }
lv_obj_t* get_error() { return get_child(get_foot(), {1}); }
lv_obj_t* get_split() { return get_child(get_foot(), {2}); }

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

void settle() {
  advance_sim_app(20);
  lv_obj_update_layout(lv_screen_active());
}

// The text and layout checks of a state the run passes through (the last one gets them anyway).
void check_state(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  // The rest and the button never ride up over the values.
  const int32_t values_end = get_area(get_top()).y2;
  const int32_t foot_start = get_area(get_foot()).y1;
  expect(foot_start > values_end, std::string(what) + ": the foot starts at y " + std::to_string(foot_start) +
                                      ", over the values ending at y " + std::to_string(values_end));
  const lv_area_t split = get_area(get_split());
  expect(split.y2 <= 423, std::string(what) + ": the split button ends at y " + std::to_string(split.y2));
}

bool tap(std::string_view text) {
  if (!tap_sim_text(text)) return false;
  settle();
  return true;
}

size_t count_sets() {
  size_t count = 0;
  for (const session::LoggedSet& set : get_sim_training()->get_state().sets) count += set.is_hidden ? 0 : 1;
  return count;
}

void open_session(const AppStart& start) {
  start_sim_app(start);
  tap("Routine B");  // HOME's split bar: NEXT, or IN PROGRESS while one runs
}

// The form's figures: each stepper's value is a text_line whose first span is the figure.
std::string read_figure(std::initializer_list<int32_t> path) {
  lv_span_t* span = lv_spangroup_get_child(get_child(get_top(), path), 0);
  return span != nullptr ? span->txt : "";
}
std::string read_weight() { return read_figure({2, 2, 1, 0}); }
std::string read_reps() { return read_figure({3, 1, 1, 0}); }
bool is_weight(const std::string& value) { return read_weight() == value; }

// The accent pixels along the rest's line.
int32_t measure_rest_line() {
  lv_refr_now(nullptr);
  const lv_area_t line = get_area(get_rest_line());
  const auto accent = lv_color_to_u16(ui_kit::kColorAccent);
  int32_t count = 0;
  for (int32_t x = line.x1; x <= line.x2; ++x) {
    const auto pixel = read_sim_pixel(x, line.y1 + 1);
    if (pixel && lv_color_to_u16(lv_color_hex(*pixel)) == accent) ++count;
  }
  return count;
}

void open_first() {
  open_session({});
  expect_text("HOME");
  expect_no_text("09:41");  // no status bar
  expect_text("Set 1 of 3");
  expect_text("Log set 1");
  const lv_area_t list = get_area(get_list());
  expect(lv_area_get_width(&list) == 184, "the list is " + std::to_string(lv_area_get_width(&list)) + " px wide");
  expect(lv_obj_get_child_count(get_list()) == 7, "the list has not 7 rows");
  const lv_area_t last = get_area(lv_obj_get_child(get_list(), -1));
  expect(last.y2 <= list.y2, "the last row ends at y " + std::to_string(last.y2));
  // One column of - and one of +.
  for (const int32_t button : {0, 2}) {
    const lv_area_t weight = get_area(get_child(get_top(), {2, 2, button}));
    const lv_area_t reps = get_area(get_child(get_top(), {3, 1, button}));
    expect(weight.x1 == reps.x1 && weight.x2 == reps.x2, "the steppers' buttons don't line up");
  }
  check_state("session opened");
  // No session runs: the variant only changes what the list shows.
  tap("B2");
  expect_text("Decline press");
  expect_no_text("Skull crushers");
  tap("B1");
  expect_text("Skull crushers");
  // A row picks its exercise.
  tap("Deadlifts");
  expect(std::string(lv_label_get_text(get_title())) == "DEADLIFTS", "the form is not the tapped row's");
  tap("Shoulder press");
  // A long figure fits between the buttons.
  tap("Deadlifts");
  lv_obj_t* more = get_child(get_top(), {2, 2, 2});
  for (int32_t i = 0; i < 39; ++i) lv_obj_send_event(more, LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  check_state("session long weight");
  const lv_area_t figure = get_area(get_child(get_top(), {2, 2, 1, 0}));
  const lv_area_t column = get_area(get_child(get_top(), {2, 2, 1}));
  expect(figure.x1 >= column.x1 - 6 && figure.x2 <= column.x2 + 6, "a long weight reaches a button");
  tap("Shoulder press");
}

void open_rest() {
  open_session({});
  const size_t before = count_sets();
  tap("Log set 1");
  expect(count_sets() == before + 1, "the set was not logged");
  advance_sim_app(1'000);
  settle();
  expect_text("Set 2 of 3");
  expect_text("Log set 2");
  expect_text("1:29");
  check_state("session rest");
  const int32_t early = measure_rest_line();
  advance_sim_app(30'000);
  settle();
  expect_text("0:59");
  expect(measure_rest_line() > early + 50, "the rest's line did not grow");
  tap("+1 min");
  expect_text("1:59");
  // HOME and back: the longer rest is kept.
  tap("HOME");
  expect_text("In progress");
  tap("Routine B");
  expect_text("1:59");
}

journal::Record make_newer(const journal::RecordId& id, journal::RecordKind kind, std::string data);

// The readout's time left, in seconds ("1:29").
int32_t read_rest_left() {
  const std::string text = lv_label_get_text(get_rest_time());
  const size_t colon = text.find(':');
  if (colon == std::string::npos || text.starts_with('+')) return -1;
  return std::stoi(text.substr(0, colon)) * 60 + std::stoi(text.substr(colon + 1));
}

// The web app's `+1 MIN` pulled in: a rest change for the last set (GLOSSARY "Rest change"); `is_hidden`: a newer
// version that takes it back.
void pull_rest_change(int64_t changed_at_ms, bool is_hidden) {
  history::TrainingStore& training = *get_sim_training();
  const session::LoggedSet last = training.get_state().sets.back();
  const session::RestChange change{.id = journal::RecordId::parse_hex("c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0").value(),
                                   .session_id = last.session_id,
                                   .set_id = last.id,
                                   .add_ms = 60'000};
  journal::Record record =
      make_newer(change.id, journal::RecordKind::rest_change, session::encode_rest_change_data(change));
  record.kind_name = "rest_change";
  record.changed_at_ms = changed_at_ms;
  record.is_hidden = is_hidden;
  record.writer = journal::RecordId::parse_hex("eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee").value();
  training.store_pulled({record}, [](shared::Result<int32_t>) {});
  advance_sim_app(1'000);  // the append, then the rest's next tick
  settle();
}

void open_rest_synced() {
  open_session({});
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  const session::LoggedSet last = get_sim_training()->get_state().sets.back();
  int32_t before = read_rest_left();
  pull_rest_change(last.changed_at_ms + 1, false);
  int32_t grown = read_rest_left() - before;
  expect(grown >= 58 && grown <= 60, "a pulled rest change moved the readout by " + std::to_string(grown) + " s");
  check_state("session rest synced");
  before = read_rest_left();
  tap("+1 min");
  grown = read_rest_left() - before;
  expect(grown >= 59 && grown <= 60, "+1 MIN on a pulled change moved the readout by " + std::to_string(grown) + " s");
  before = read_rest_left();
  pull_rest_change(last.changed_at_ms + 2, true);  // the web's minute taken back; the board's stays
  grown = read_rest_left() - before;
  expect(grown >= -62 && grown <= -60, "a taken-back change moved the readout by " + std::to_string(grown) + " s");
}

// The server's `live` message for the iPad's set (and its +1 MIN) lands before the board pulls it: the readout shows
// the server's rest at once (review I1, I2).
void open_live_before_pull() {
  AppStart start;
  start.sync.is_paired = true;
  open_session(start);
  tap("Log set 1");
  advance_sim_app(10'000);  // the first sync done, the set with it: the server's message below covers it
  settle();
  demo::DemoWsClient& socket = *get_sim_changes_socket();
  expect(socket.is_started, "the changes channel did not connect");
  if (has_sim_failure()) return;
  socket.open();
  // How long ago the own set was logged, read off its own rest (the first sync's pushes take simulated time).
  const int32_t own_left = read_rest_left();
  const session::LoggedSet own = get_sim_training()->get_state().sets.back();
  const session::Session* running = get_sim_training()->get_state().find_session(own.session_id);
  const demo::DemoSyncServer& server = *get_sim_sync_server();
  const int64_t ipad_at = own.logged_at_ms + 5'000;
  const int64_t ends = ipad_at + 90'000 + 60'000;  // the iPad's set, its rest and a +1 MIN
  const std::string ipad_set = "5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e";
  socket.deliver(R"({"type":"live","db_id":")" + server.get_db_id() + R"(","change_no":)" +
                 std::to_string(server.get_last_change_no() + 2) + R"(,"server_time_ms":)" + std::to_string(ipad_at) +
                 R"(,"session":{"id":")" + own.session_id.to_hex() + R"(","twins":[],"routine_id":")" +
                 running->routine_id->to_hex() + R"(","variant":1,"started_at_ms":)" +
                 std::to_string(running->started_at_ms) + R"(,"ends_at_ms":)" + std::to_string(ipad_at + 7'200'000) +
                 R"(,"last_set":{"id":")" + ipad_set + R"(","exercise_id":")" + own.exercise_id.to_hex() +
                 R"(","logged_at_ms":)" + std::to_string(ipad_at) + R"(},"rest":{"set_id":")" + ipad_set +
                 R"(","ends_at_ms":)" + std::to_string(ends) + R"(,"total_ms":150000},"next":{"exercise_id":")" +
                 own.exercise_id.to_hex() + R"(","set_no":3}}})");
  advance_sim_app(1'000);  // a push in flight holds it until its reply (ShownLiveState::on_push_ended)
  settle();
  const int32_t elapsed_s = 90 - own_left + 1;
  // Never more left than the whole rest (150 s).
  const int32_t expected =
      std::min<int32_t>(static_cast<int32_t>((ends - own.logged_at_ms) / 1000) - elapsed_s, 150);
  const int32_t left = read_rest_left();
  expect(std::abs(left - expected) <= 2, "the readout shows " + std::to_string(left) + " s, the server's rest " +
                                              std::to_string(expected) + " s");
  // The server's next set is 3 (the iPad's set 2 not pulled): the form says so (re-review R1).
  expect_text("Set 3 of 3");
  check_state("session live before pull");
  // LOG SET in that window writes set 3, not a second set 2.
  expect_text("Log set 3");
  if (has_sim_failure()) return;
  tap("Log set 3");
  advance_sim_app(500);
  const session::LoggedSet written = get_sim_training()->get_state().sets.back();
  expect(written.set_number == 3, "LOG SET wrote set " + std::to_string(written.set_number));
}

// Another device's set pulled into the running session moves the selection to what comes next, without a tap.
void open_follow() {
  open_session({});
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  history::TrainingStore& training = *get_sim_training();
  const session::LoggedSet own = training.get_state().sets.back();
  const session::Session* running = training.get_state().find_session(own.session_id);
  const routines::Routine* routine = running->routine_id ? training.get_state().find_routine(*running->routine_id) : nullptr;
  expect(routine != nullptr && routine->entries.size() >= 2, "the session's routine has fewer than two exercises");
  if (has_sim_failure()) return;
  const exercises::Exercise* other = training.get_state().find_exercise(routine->entries[1].exercise_id);
  tap(other->name.c_str());  // the screen now shows another exercise
  // The iPad's set of the first exercise, pulled.
  session::LoggedSet ipad = own;
  ipad.id = journal::RecordId::parse_hex("5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e").value();
  ipad.logged_at_ms = own.logged_at_ms + 5'000;
  ipad.set_number = 2;
  ipad.seq = 0;
  journal::Record record = make_newer(ipad.id, journal::RecordKind::set, session::encode_set_data(ipad));
  record.kind_name = "set";
  record.changed_at_ms = ipad.logged_at_ms;
  record.writer = journal::RecordId::parse_hex("eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee").value();
  training.store_pulled({record}, [](shared::Result<int32_t>) {});
  advance_sim_app(1'000);
  settle();
  const exercises::Exercise* first = training.get_state().find_exercise(own.exercise_id);
  std::string title = first->name;
  for (char& c : title) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  expect(std::string(lv_label_get_text(get_title())) == title, "the selection did not move to the pulled set's next");
  expect_text("Log set 3");
  check_state("session follow");
}

void open_rest_over() {
  open_session({});
  tap("Log set 1");
  advance_sim_app(98'000);
  settle();
  expect_text("+0:08");
  expect_no_text("+1 min");
  const lv_color_t color = lv_obj_get_style_text_color(get_rest_time(), LV_PART_MAIN);
  expect(lv_color_eq(color, ui_kit::kColorAccentText), "the time over the rest is not in the accent");
  check_state("session rest over");
}

void open_menu_and_undo() {
  open_session({});
  const size_t before = count_sets();
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  tap(ui_kit::kIconExpandLess);
  expect_text("Undo set 1");
  tap("Undo set 1");
  expect(count_sets() == before, "the set was not undone");
  expect_text("Set 1 of 3");
  expect_no_text("+1 min");
  expect_no_text("Undo set 1");
  check_state("session undone");
  // The shot: the menu over the rest.
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  tap(ui_kit::kIconExpandLess);
  expect_text("Undo set 1");
  // No sliver of +1 MIN above the menu.
  lv_obj_t* menu = get_child(lv_obj_get_child(lv_screen_active(), -1), {0});
  lv_obj_t* add_minute = get_child(get_foot(), {0, 0, 1});
  expect(!lv_obj_has_flag(add_minute, LV_OBJ_FLAG_HIDDEN), "no +1 MIN under the menu");
  expect(get_area(menu).y1 <= get_area(add_minute).y1,
         "+1 MIN shows above the menu: it starts at y " + std::to_string(get_area(add_minute).y1) + ", the menu at " +
             std::to_string(get_area(menu).y1));
  const int32_t gap = get_area(get_split()).y1 - get_area(menu).y2 - 1;
  expect(gap == 8, "the menu stands " + std::to_string(gap) + " px above LOG, not 8");
}

// The centre of the split button's main part.
std::array<int32_t, 2> get_log_point() {
  const lv_area_t area = get_area(get_split());
  return {area.x1 + 60, (area.y1 + area.y2) / 2};
}

void open_double_tap() {
  open_session({});
  const size_t before = count_sets();
  lv_obj_t* main_part = lv_obj_get_child(get_split(), 0);
  // Twice before the write is done.
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  settle();
  expect(count_sets() == before + 1, "two taps in one frame logged " + std::to_string(count_sets() - before));
  expect_text("Set 2 of 3");
  advance_sim_app(1'000);
  settle();
  // A finger's double tap: two taps 200 ms apart.
  SimStep once;
  once.tap_at = get_log_point();
  once.wait_ms = 0;
  const SimStep twice[] = {once, once};
  run_sim_walk(twice);
  settle();
  expect(count_sets() == before + 2, "a double tap logged " + std::to_string(count_sets() - before - 1));
  expect_text("Set 3 of 3");
  advance_sim_app(1'000);
  settle();
  run_sim_walk(std::span<const SimStep>(&once, 1));
  settle();
  expect(count_sets() == before + 3, "a tap a second later did not log");
  // Three of three done: one more can be.
  expect_text("Log set 4");
  // HOME and back inside the hold-off: the screen is new, the hold-off is not over.
  advance_sim_app(1'000);
  settle();
  expect_text("Set 4");
  run_sim_walk(std::span<const SimStep>(&once, 1));
  settle();
  expect(count_sets() == before + 4, "the fourth set was not logged");
  tap("HOME");
  tap("Routine B");
  run_sim_walk(std::span<const SimStep>(&once, 1));
  settle();
  expect(count_sets() == before + 4, "a tap after HOME and back logged inside the hold-off");
  advance_sim_app(1'000);
  settle();
  run_sim_walk(std::span<const SimStep>(&once, 1));
  settle();
  expect(count_sets() == before + 5, "the hold-off did not end on the new screen");
  expect(!is_shown("Set 4 of 3"), "past the plan the label says 'of'");
}

// The session record is written with the variant of the tap on LOG: a tag tapped before the answer must not move the
// screen off it.
void open_busy_variant() {
  open_session({});
  const size_t before = count_sets();
  lv_obj_t* variants = lv_obj_get_child(lv_obj_get_child(get_page(), 0), -1);
  lv_obj_send_event(lv_obj_get_child(get_split(), 0), LV_EVENT_CLICKED, nullptr);
  for (const int32_t index : {0, 1}) {
    lv_obj_t* segment = lv_obj_get_child(variants, index);
    expect(!lv_obj_has_flag(segment, LV_OBJ_FLAG_CLICKABLE), "a tag takes taps while LOG is written");
    const lv_color_t words = lv_obj_get_style_text_color(get_child(segment, {0, 0}), LV_PART_MAIN);
    expect(lv_color_eq(words, ui_kit::kColorSecondaryLabel), "a tag's words are not dim while LOG is written");
  }
  expect(lv_color_eq(lv_obj_get_style_border_color(variants, LV_PART_MAIN), ui_kit::kColorOff),
         "the tags' outline is not off while LOG is written");
  // Sent past the missing flag: the controller refuses it too.
  lv_obj_send_event(lv_obj_get_child(variants, 1), LV_EVENT_CLICKED, nullptr);
  settle();
  expect(count_sets() == before + 1, "the set was not logged");
  const history::TrainingState& state = get_sim_training()->get_state();
  const session::Session* session = state.find_session(state.sets.back().session_id);
  expect(session != nullptr && session->variant_index == 0, "the session record is not on B1");
  expect_text("Skull crushers");
  expect_no_text("Decline press");
  variants = lv_obj_get_child(lv_obj_get_child(get_page(), 0), -1);
  expect(lv_obj_has_state(lv_obj_get_child(variants, 0), LV_STATE_CHECKED), "B1 is not picked");
  // After the hold-off the tags work again, and the record follows.
  advance_sim_app(1'000);
  settle();
  variants = lv_obj_get_child(lv_obj_get_child(get_page(), 0), -1);
  expect(lv_obj_has_flag(lv_obj_get_child(variants, 1), LV_OBJ_FLAG_CLICKABLE), "B2 stays off after the hold-off");
  expect(lv_color_eq(lv_obj_get_style_border_color(variants, LV_PART_MAIN), ui_kit::kColorSeparator),
         "the tags' outline stays off");
  tap("B2");
  expect_text("Decline press");
  session = state.find_session(state.sets.back().session_id);
  expect(session != nullptr && session->variant_index == 1, "the session record did not follow to B2");
  check_state("session busy variant");
}

// HOME's split bar is off, so the screen is reached over OTHER ROUTINE: to look, not to log.
void open_journal_unavailable() {
  start_sim_app({.is_journal_unavailable = true});
  tap(ui_kit::kIconExpandMore);  // the split bar's chevron part: OTHER ROUTINE
  tap("Routine B");
  expect_text("Log unreadable. Nothing erased");
  expect(lv_color_eq(lv_obj_get_style_text_color(get_error(), LV_PART_MAIN), ui_kit::kColorWarn),
         "the storage line is not in warn");
  lv_obj_t* main_part = lv_obj_get_child(get_split(), 0);
  lv_obj_t* menu_part = lv_obj_get_child(get_split(), -1);
  expect(!lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG takes a tap without a journal");
  expect(!lv_obj_has_flag(menu_part, LV_OBJ_FLAG_CLICKABLE), "the menu opens without a journal");
  // A tag still shows the other variant.
  tap("B2");
  expect_text("Decline press");
  expect_text("Log unreadable. Nothing erased");
  check_state("session journal unavailable");
}

// A journal that is read but takes nothing, under a running session: everything still fits above the media bar.
void open_journal_read_only() {
  start_sim_app({.running_minutes_ago = 1, .is_journal_read_only = true});
  tap("Routine B · B1");  // HOME's button is off
  expect_text("Newer log. Nothing is saved");
  expect_text("+1 min");  // the rest counts down all the same
  expect(lv_obj_get_height(get_error()) == 22, "the storage line is not one line");
  expect(!lv_obj_has_flag(lv_obj_get_child(get_split(), 0), LV_OBJ_FLAG_CLICKABLE), "LOG takes a tap");
  check_state("session journal read only");
  // The tightest: a name of two lines. Its row's name is cut in the list, so the row is tapped by its place.
  lv_obj_send_event(lv_obj_get_child(get_list(), 5), LV_EVENT_CLICKED, nullptr);
  settle();
  expect_text("Newer log. Nothing is saved");
  expect(lv_obj_get_height(get_error()) == 22, "the storage line is not one line");
  expect_text("+1 min");
  check_state("session journal read only, long name");
}

// Another screen's write (SETTINGS, left a moment ago) is in flight as the session opens: LOG is off, and comes back
// by itself when that write ends. No rest and no session, so nothing else redraws the screen.
void open_other_write() {
  start_sim_app({});
  tap("SETTINGS");
  tap("Reminders");
  // Weekly target's + (the group page: status bar, header, column; its rows, then the row's value box).
  lv_obj_t* more = get_child(lv_screen_active(), {2, 0, 0, 1, 0, 2});
  lv_obj_send_event(more, LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  // No time passes from here: back to the tab starts the write (the back's own job, run alone), and its answer is
  // still due.
  lv_obj_send_event(get_child(lv_screen_active(), {1, 0}), LV_EVENT_CLICKED, nullptr);
  for (int32_t job = 0; job < 8 && !is_shown("HOME"); ++job) SimMainLoop::get().run_one_due_job();
  lv_obj_update_layout(lv_screen_active());
  tap_sim_text("HOME");
  tap_sim_text("Routine B");
  expect(get_sim_training()->is_writing(), "no write in flight");
  lv_obj_t* main_part = lv_obj_get_child(get_split(), 0);
  expect(!lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG takes a tap during another write");
  advance_sim_app(500);
  settle();
  expect(!get_sim_training()->is_writing(), "the write did not end");
  expect(lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG stays off after the other write");
  const size_t before = count_sets();
  tap("Log set 1");
  expect(count_sets() == before + 1, "the set was not logged");
}

// Another screen's write that starts only after the session screen is drawn with LOG on (as SETTINGS' did when the
// tab still held its steppers; a settings record here). A tap on LOG in that window logs nothing, so LOG goes off to
// say so, and comes back when the write ends.
void open_other_write_tap() {
  start_sim_app({.running_minutes_ago = 1});
  const size_t before = count_sets();
  tap_sim_text("Routine B · B1");
  settle();
  // No time passes from here: the write's answer is still due.
  history::TrainingSettings values = get_sim_training()->get_state().settings;
  values.weekly_target += 1;
  get_sim_training()->save({settings::to_settings_record(values, {.unix_ms = journal::kBuildFloorUnixMs + 1})}, [](shared::Result<void>) {});
  expect(get_sim_training()->is_writing(), "no write in flight");
  lv_obj_t* main_part = lv_obj_get_child(get_split(), 0);
  expect(lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG is not drawn on as the screen opens");
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  expect(count_sets() == before, "a set was logged during another write");
  expect(!lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG stays on after a tap that logged nothing");
  advance_sim_app(500);
  settle();
  expect(lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG stays off after the other write");
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  settle();
  expect(count_sets() == before + 1, "the set was not logged");
}

// A newer version of a seed routine, as the web app's edit comes over a pull.
journal::Record make_pulled_routine() {
  const routines::Routine routine = routines::make_seed_routines().front();
  journal::Record record;
  record.id = routine.id;
  record.kind = journal::RecordKind::routine;
  record.changed_at_ms = 1;
  record.data = routines::encode_routine_data(routine);
  return record;
}

// Sync's writes under the session screen. Its ack (the marks) is no write LOG waits for: LOG stays on and logs. A
// pulled page's append is one: a tap on LOG while it is written logs nothing, LOG goes off to say so, and comes back
// by itself (the same path as open_other_write_tap, through the store call SyncService makes).
void open_sync_write() {
  open_session({.running_minutes_ago = 1, .sync = {.is_paired = true}});
  advance_sim_app(10'000);  // the demo journal's first sync cycle
  settle();
  journal::JournalWriter& writer = *get_sim_journal_writer();
  expect(writer.get_sync_marks().acked_seq == writer.get_last_seq(), "the sets were not sent");
  lv_obj_t* main_part = lv_obj_get_child(get_split(), 0);
  size_t before = count_sets();
  bool is_marked = false;
  writer.write_sync_marks(writer.get_sync_marks(), [&is_marked](shared::Result<void>) { is_marked = true; });
  expect(!is_marked && !get_sim_training()->is_writing(), "a marks write makes the store busy");
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  expect(get_sim_training()->is_writing(), "a tap on LOG during the ack's write logged nothing");
  settle();
  expect(is_marked && count_sets() == before + 1, "the set was not logged");
  advance_sim_app(1'000);  // the hold-off
  settle();

  before = count_sets();
  int32_t stored = 0;
  get_sim_training()->store_pulled({make_pulled_routine()},
                                   [&stored](shared::Result<int32_t> result) { stored = result.value_or(-1); });
  expect(get_sim_training()->is_writing(), "no pulled append in flight");
  expect(lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG is not drawn on as the pull starts");
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  expect(!lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG stays on after a tap that logged nothing");
  advance_sim_app(500);
  settle();
  expect(stored == 1 && count_sets() == before, "the pull stored " + std::to_string(stored) + ", or LOG logged");
  expect(lv_obj_has_flag(main_part, LV_OBJ_FLAG_CLICKABLE), "LOG stays off after the pull's write");
  lv_obj_send_event(main_part, LV_EVENT_CLICKED, nullptr);
  settle();
  expect(count_sets() == before + 1, "the set was not logged after the pull");
}

// A refused set keeps what the form was set to, not the prefill, also after another row was looked at.
void open_full() {
  open_session({.is_journal_full = true});
  const size_t before = count_sets();
  const std::string prefill_weight = read_weight();
  const std::string prefill_reps = read_reps();
  lv_obj_send_event(get_child(get_top(), {2, 2, 2}), LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_send_event(get_child(get_top(), {3, 1, 2}), LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  const std::string weight = read_weight();
  const std::string reps = read_reps();
  expect(weight != prefill_weight && reps != prefill_reps, "the steppers did not step");
  const auto expect_kept = [&](const std::string& when) {
    expect(read_weight() == weight && read_reps() == reps,
           when + " the form shows " + read_weight() + " x " + read_reps() + ", not " + weight + " x " + reps);
  };
  tap("Log set 1");
  expect_text("Not saved: the training log is full");
  expect(count_sets() == before, "a full journal took a set");
  expect_text("Log set 1");
  expect_kept("after the refusal");
  expect(lv_color_eq(lv_obj_get_style_text_color(get_error(), LV_PART_MAIN), ui_kit::kColorWarn),
         "the refusal is not in warn");
  check_state("session full");
  lv_obj_send_event(lv_obj_get_child(get_list(), 1), LV_EVENT_CLICKED, nullptr);
  settle();
  lv_obj_send_event(lv_obj_get_child(get_list(), 0), LV_EVENT_CLICKED, nullptr);
  settle();
  expect_kept("back on the row");
  // A running session on a full journal: the variant can't be written, so the screen stays on the session's.
  open_session({.running_minutes_ago = 1, .is_journal_full = true});
  tap("B2");
  expect_text("Not saved: the training log is full");
  expect_text("Skull crushers");
  expect_no_text("Decline press");
  lv_obj_t* variants = lv_obj_get_child(lv_obj_get_child(get_page(), 0), -1);
  expect(lv_obj_has_state(lv_obj_get_child(variants, 0), LV_STATE_CHECKED), "B1 is not picked after a refused B2");
  // The tightest form: a name of two lines, the rest and the refusal.
  // Its row's name is cut in the list, so the row is tapped by its place.
  lv_obj_send_event(lv_obj_get_child(get_list(), 5), LV_EVENT_CLICKED, nullptr);
  settle();
  expect(lv_obj_get_height(get_title()) == 64, "the long name is not two lines");
  tap("Log set 1");
  expect_text("Not saved: the training log is full");
  expect(lv_obj_get_height(get_title()) == 32, "the title keeps two lines beside the rest and the refusal");
  check_state("session full while resting");
}

// Two hours after its last set the session is over, on the screen too: no tap, the counts start again.
void open_ended() {
  open_session({});
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  expect_text("Set 2 of 3");
  advance_sim_app(2 * 60 * 60 * 1'000 - 60'000);
  settle();
  expect_text("Set 2 of 3");
  expect_no_text("+1 min");
  advance_sim_app(120'000);
  settle();
  expect_text("Set 1 of 3");
  expect_text("Log set 1");
  check_state("session ended");
}

void open_long_name() {
  start_sim_app({});
  tap(ui_kit::kIconExpandMore);  // the split bar's chevron part: OTHER ROUTINE
  tap("Routine A");
  tap("A2");
  tap("Log set 1");
  advance_sim_app(1'000);
  settle();
  tap("Dumbbell shrugs");
  expect(lv_obj_get_height(get_title()) == 64, "the long name is not two lines");
  expect(is_shown("+1 min"), "no rest under the long name");
  check_state("session long name");
}

// A version of a seed record newer than the seed.
journal::Record make_newer(const journal::RecordId& id, journal::RecordKind kind, std::string data) {
  journal::Record record;
  record.id = id;
  record.kind = kind;
  record.changed_at_ms = 1;
  record.data = std::move(data);
  return record;
}

// The shoulder press's form at 8 kg (the demo history puts it at 9).
void open_shoulder_press_at_8(const AppStart& start) {
  open_session(start);
  tap("Shoulder press");
  lv_obj_t* less = get_child(get_top(), {2, 2, 0});
  for (int32_t i = 0; i < 8 && !is_weight("8"); ++i) {
    lv_obj_send_event(less, LV_EVENT_SHORT_CLICKED, nullptr);
    settle();
  }
  expect(is_weight("8"), "the weight did not reach 8 kg");
}

void check_handle_bracket();

void open_dumbbell() {
  open_shoulder_press_at_8({});
  tap("Weight");
  expect_text("Dumbbell load");
  expect_text("Each side 3.5 kg: 2.5 + 0.5 + 0.5");
  expect_text("Lighter");
  tap("Use 7.25 kg");
  expect_no_text("Dumbbell load");
  expect(is_weight("7.25"), "USE did not set the weight");
  // The shot: the layer for 8 kg again.
  lv_obj_t* more = get_child(get_top(), {2, 2, 2});
  for (int32_t i = 0; i < 3; ++i) lv_obj_send_event(more, LV_EVENT_SHORT_CLICKED, nullptr);
  settle();
  expect(is_weight("8"), "the weight is not back at 8 kg");
  tap("Weight");
  check_handle_bracket();
}

void open_dumbbell_short() {
  session::WeightPlate plate = session::make_seed_plates().at(1);
  plate.count = 6;
  open_shoulder_press_at_8({.extra_records = {make_newer(plate.id, journal::RecordKind::weight_plate,
                                                         session::encode_weight_plate_data(plate))}});
  tap("Weight");
  expect_text("Short of 0.5 kg plates: need 8, you own 6");
  expect_text("Nearest you can load");
  expect_text("Use 7.25 kg");
}

// The first object under obj that `is_wanted` accepts.
lv_obj_t* find_under(lv_obj_t* obj, const std::function<bool(lv_obj_t*)>& is_wanted) {
  if (is_wanted(obj)) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_under(lv_obj_get_child(obj, static_cast<int32_t>(index)), is_wanted)) return found;
  }
  return nullptr;
}

constexpr int32_t kDrawingWidth = 405;  // ui_kit's dumbbell drawing
constexpr int32_t kSleevePx = 134;      // a side's room for plates
constexpr int32_t kHeavySidePlates = 10;  // 7 x 2.5 and 3 x 0.5

lv_obj_t* get_layer() { return lv_obj_get_child(lv_screen_active(), -1); }

lv_obj_t* get_drawing() {
  return find_under(get_layer(), [](lv_obj_t* obj) { return lv_obj_get_width(obj) == kDrawingWidth; });
}

// Ten plates a side narrowed into the sleeve: the seven tall (missing, warn) ones stay within it, and not every plate
// is named.
void check_narrowed_drawing() {
  lv_obj_t* drawing = find_under(lv_obj_get_child(lv_screen_active(), -1),
                                 [](lv_obj_t* obj) { return lv_obj_get_width(obj) == kDrawingWidth; });
  expect(drawing != nullptr, "no dumbbell drawing");
  if (drawing == nullptr) return;
  lv_refr_now(nullptr);
  const lv_area_t area = get_area(drawing);
  const auto warn = lv_color_to_u16(ui_kit::kColorWarn);
  int32_t first = area.x2, last = area.x1;
  // Above the small plates only the tall ones are drawn.
  for (int32_t y = area.y1 + 4; y < area.y1 + 24; ++y) {
    for (int32_t x = area.x1; x < area.x1 + kDrawingWidth / 2; ++x) {
      const auto pixel = read_sim_pixel(x, y);
      if (!pixel || lv_color_to_u16(lv_color_hex(*pixel)) != warn) continue;
      first = std::min(first, x);
      last = std::max(last, x);
    }
  }
  const int32_t stack = last - first + 1;
  expect(stack > 0 && stack <= kSleevePx, "the tall plates are " + std::to_string(stack) + " px wide");
  const int32_t named = ui_kit::count_dumbbell_named_plates(drawing);
  expect(named > 0 && named < kHeavySidePlates, std::to_string(named) + " weights named a side");
}

constexpr int32_t kWeightsY = 99;  // the drawing's line of plate weights, px from its top
constexpr int32_t kLabelLinePx = 16;

// The handle bracket's words under the grip (HANDLE 1.25 KG): one line, above the plates' weights, and no plate pixel
// within 2 px of them, whatever the load.
void check_handle_bracket() {
  lv_obj_t* drawing = get_drawing();
  expect(drawing != nullptr, "no dumbbell drawing");
  if (drawing == nullptr) return;
  lv_obj_t* label = find_under(drawing, [](lv_obj_t* obj) {
    return lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)) == "HANDLE 1.25 KG";
  });
  expect(label != nullptr, "no HANDLE 1.25 KG under the grip");
  if (label == nullptr) return;
  lv_refr_now(nullptr);
  const lv_area_t box = get_area(drawing);
  const lv_area_t at = get_area(label);
  expect(at.y2 - at.y1 + 1 == kLabelLinePx, "the handle's words are not one line");
  expect(at.y2 < box.y1 + kWeightsY, "the handle's words reach the plates' weights");
  expect(std::abs(at.x1 + at.x2 + 1 - (2 * box.x1 + kDrawingWidth)) <= 1, "the handle's words are not centred");
  const std::array plate_colors{lv_color_to_u16(ui_kit::kColorAccent), lv_color_to_u16(ui_kit::kColorAccentFill),
                                lv_color_to_u16(ui_kit::kColorWarn)};
  int32_t touched = 0;
  for (int32_t y = at.y1; y <= at.y2; ++y) {
    for (int32_t x = at.x1 - 2; x <= at.x2 + 2; ++x) {
      const auto pixel = read_sim_pixel(x, y);
      if (pixel && std::ranges::count(plate_colors, lv_color_to_u16(lv_color_hex(*pixel))) > 0) ++touched;
    }
  }
  expect(touched == 0, std::to_string(touched) + " plate pixels by the handle's words");
}

// A load too tall for the layer scrolls; USE does not scroll with it.
void check_use_inside_layer() {
  lv_obj_t* layer = lv_obj_get_child(lv_screen_active(), -1);
  lv_obj_t* use = find_under(layer, [](lv_obj_t* obj) {
    return lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)).starts_with("USE ");
  });
  expect(use != nullptr, "no USE");
  if (use == nullptr) return;
  lv_obj_t* button = use;
  while (button != nullptr && !lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE)) button = lv_obj_get_parent(button);
  expect(button != nullptr, "USE takes no tap");
  if (button == nullptr) return;
  const lv_area_t frame = get_area(lv_obj_get_child(layer, 0));
  const lv_area_t at = get_area(button);
  expect(at.y2 < frame.y2 && at.y2 - at.y1 + 1 == 48, "USE ends at y " + std::to_string(at.y2) + ", past the layer");
}

// Far past what the plates make: a side too long for every weight to be named.
void open_dumbbell_heavy() {
  open_session({});
  tap("Shoulder press");
  lv_obj_t* more = get_child(get_top(), {2, 2, 2});
  for (int32_t i = 0; i < 120; ++i) lv_obj_send_event(more, LV_EVENT_SHORT_CLICKED, nullptr);  // 39 kg
  settle();
  tap("Weight");
  expect_text("Nearest you can load");
  check_narrowed_drawing();
  check_handle_bracket();
  check_use_inside_layer();
}

// ENTERED's - or + in the layer (the form's own steppers lie under it).
void step_in_layer(const char* glyph) {
  lv_obj_t* icon = find_under(get_layer(), [glyph](lv_obj_t* obj) {
    return lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)) == glyph;
  });
  expect(icon != nullptr, std::string("no ") + glyph + " in the layer");
  if (icon == nullptr) return;
  lv_obj_send_event(lv_obj_get_parent(icon), LV_EVENT_SHORT_CLICKED, nullptr);
}

// What LVGL is asked to redraw.
std::vector<lv_area_t>& get_redrawn() {
  static std::vector<lv_area_t> areas;
  return areas;
}

void record_redrawn(lv_event_t* e) { get_redrawn().push_back(*static_cast<const lv_area_t*>(lv_event_get_param(e))); }

bool is_inside(const lv_area_t& area, const lv_area_t& frame) {
  return area.x1 >= frame.x1 && area.y1 >= frame.y1 && area.x2 <= frame.x2 && area.y2 <= frame.y2;
}

// Whether ENTERED's - or + in the layer takes a tap.
bool can_step_in_layer(const char* glyph) {
  lv_obj_t* icon = find_under(get_layer(), [glyph](lv_obj_t* obj) {
    return lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)) == glyph;
  });
  return icon != nullptr && lv_obj_has_flag(lv_obj_get_parent(icon), LV_OBJ_FLAG_CLICKABLE);
}

// Let a run end.
void let_plates_settle() { run_sim_frames(ui_kit::kPlateRunMs + 50); }

// Opened at the form's 8 kg: + takes what it loads (8.25, the plates stay), - goes to 7.25 (a 0.5 comes off), then +
// puts it back on (the motion the scenario checks).
void open_dumbbell_more_tap() {
  open_shoulder_press_at_8({});
  tap("Weight");
  expect_text("Use 7.25 kg");
  step_in_layer(ui_kit::kIconAdd);
  settle();
  expect(is_weight("8.25"), "+ at 8 kg did not take the 8.25 it loads");
  expect(get_drawing() != nullptr && !ui_kit::is_dumbbell_drawing_moving(get_drawing()), "the same plates moved");
  expect_no_text("Use 7.25 kg");  // exact: no other load
  expect(!can_step_in_layer(ui_kit::kIconAdd), "+ takes a tap past the heaviest load the plates make");
  step_in_layer(ui_kit::kIconRemove);
  settle();
  let_plates_settle();
  expect(is_weight("7.25"), "- did not go to 7.25");
  step_in_layer(ui_kit::kIconAdd);
  settle();
  expect(is_weight("8.25"), "+ did not go back to 8.25");
  expect_text("Each side 3.5 kg: 2.5 + 0.5 + 0.5");
}

void open_dumbbell_more() {
  open_dumbbell_more_tap();
  // While the plates move only the drawing is redrawn, every frame of the run.
  lv_refr_now(nullptr);
  lv_obj_t* drawing = get_drawing();
  expect(drawing != nullptr && ui_kit::is_dumbbell_drawing_moving(drawing), "the plates do not move");
  if (drawing == nullptr) return;
  // The display rounds what it redraws out to whole pixel pairs: a pixel more at most on each side.
  lv_area_t frame = get_area(drawing);
  lv_area_increase(&frame, 1, 1);
  get_redrawn().clear();
  lv_display_add_event_cb(lv_display_get_default(), record_redrawn, LV_EVENT_INVALIDATE_AREA, nullptr);
  let_plates_settle();
  lv_display_remove_event_cb_with_user_data(lv_display_get_default(), record_redrawn, nullptr);
  expect(!get_redrawn().empty(), "nothing redrawn while the plates move");
  for (const lv_area_t& area : get_redrawn()) {
    expect(is_inside(area, frame), "a frame redraws " + std::to_string(area.x1) + "," + std::to_string(area.y1) +
                                       " to " + std::to_string(area.x2) + "," + std::to_string(area.y2) +
                                       ", outside the drawing");
  }
  expect(!ui_kit::is_dumbbell_drawing_moving(drawing), "the plates still move after the run");

  // A fast run of taps: - - - + with no frame between them (7.25, 6.25, 3.25, 6.25 kg); it ends exact.
  for (const char* glyph : {ui_kit::kIconRemove, ui_kit::kIconRemove, ui_kit::kIconRemove, ui_kit::kIconAdd}) {
    step_in_layer(glyph);
  }
  settle();
  expect(is_weight("6.25"), "the fast run did not end at 6.25 kg");
  expect_text("Each side 2.5 kg: 2.5");
  let_plates_settle();
  expect(!ui_kit::is_dumbbell_drawing_moving(drawing), "the fast run left the plates moving");
  // Back to 8.25 for the shot.
  step_in_layer(ui_kit::kIconAdd);
  step_in_layer(ui_kit::kIconAdd);
  settle();
  expect(is_weight("8.25"), "the weight is not back at 8.25");
}

void open_dumbbell_less() {
  open_shoulder_press_at_8({});
  tap("Weight");
  step_in_layer(ui_kit::kIconRemove);
  settle();
  expect(is_weight("7.25"), "- in the layer did not set the form's weight to 7.25");
  expect_text("Each side 3 kg: 2.5 + 0.5");
  expect_no_text("Lighter");  // exact: no other load
  expect_no_text("Use 7.25 kg");
}

// × while the plates move: the layer and its run go at once; frames after it touch nothing of it.
void open_dumbbell_close_mid() {
  open_shoulder_press_at_8({});
  tap("Weight");
  step_in_layer(ui_kit::kIconRemove);
  settle();
  run_sim_frames(100);
  expect(get_drawing() != nullptr && ui_kit::is_dumbbell_drawing_moving(get_drawing()), "the plates do not move");
  lv_obj_t* close = find_under(get_layer(), [](lv_obj_t* obj) {
    return lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)) == ui_kit::kIconClose;
  });
  expect(close != nullptr, "no close glyph in the layer");
  if (close == nullptr) return;
  lv_obj_t* button = close;
  while (button != nullptr && !lv_obj_has_flag(button, LV_OBJ_FLAG_CLICKABLE)) button = lv_obj_get_parent(button);
  expect(button != nullptr, "the close glyph takes no tap");
  if (button == nullptr) return;
  lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
  settle();
  run_sim_frames(ui_kit::kPlateRunMs + 100);
  expect_no_text("Dumbbell load");
  expect(is_weight("7.25"), "the form lost the weight - set");
}

// + at 3.25 kg (two 0.5s a side) goes to 6.25 (one 2.5): the 0.5s come off, then the 2.5 goes on.
void open_dumbbell_swap() {
  open_shoulder_press_at_8({});
  tap("Weight");
  for (int32_t i = 0; i < 3; ++i) step_in_layer(ui_kit::kIconRemove);
  settle();
  let_plates_settle();
  expect(is_weight("3.25"), "the weight is not 3.25");
  step_in_layer(ui_kit::kIconAdd);
  settle();
  expect(is_weight("6.25"), "+ at 3.25 did not go to 6.25");
  expect_text("Each side 2.5 kg: 2.5");
}

// ENTERED's - until it takes no tap: the handle alone (1.25 kg), its bracket still under the grip.
void open_dumbbell_bare() {
  open_shoulder_press_at_8({});
  tap("Weight");
  for (int32_t i = 0; i < 8 && can_step_in_layer(ui_kit::kIconRemove); ++i) {
    step_in_layer(ui_kit::kIconRemove);
    settle();
  }
  let_plates_settle();
  expect(is_weight("1.25"), "- did not go down to the handle alone");
  expect_text("Each side 0 kg");
  expect(get_drawing() != nullptr && ui_kit::count_dumbbell_named_plates(get_drawing()) == 0, "a plate is named");
  check_handle_bracket();
}

void open_dumbbell_no_handle() {
  session::Handle handle = session::make_seed_handles().at(0);
  handle.count = 1;
  open_session({.extra_records = {make_newer(handle.id, journal::RecordKind::handle,
                                             session::encode_handle_data(handle))}});
  tap("Shoulder press");
  tap("Weight");
  expect_text("Add your handles and weight plates in Settings");
}

// The shoulder press with its seeded steps, its note and picture as given.
exercises::Exercise get_press(const std::string& note, bool has_picture) {
  exercises::Exercise press;
  for (const exercises::Exercise& seed : exercises::make_seed_exercises()) {
    if (seed.name == "Shoulder press") press = seed;
  }
  press.note = note;
  if (!has_picture) press.picture.clear();
  return press;
}

AppStart with_press(const exercises::Exercise& press) {
  return {.extra_records = {make_newer(press.id, journal::RecordKind::exercise,
                                       exercises::encode_exercise_data(press))}};
}

AppStart with_shoulder_press(const std::string& note, bool has_picture) {
  return with_press(get_press(note, has_picture));
}

// The how-to layer, and the label in it with this text (a label role's shown upper case).
lv_obj_t* get_how_to_layer() { return lv_obj_get_child(lv_screen_active(), -1); }
lv_obj_t* find_layer_label(std::string_view text) {
  const std::string upper = ui_kit::to_upper_latin1(text);
  return find_under(get_how_to_layer(), [text, &upper](lv_obj_t* obj) {
    if (!lv_obj_check_type(obj, &lv_label_class)) return false;
    const std::string_view shown = lv_label_get_text(obj);
    return shown == text || shown == upper;
  });
}
// A block's label, its block, the column beside the picture, the line with the picture: its first child.
lv_obj_t* get_top_line(lv_obj_t* label_beside) { return lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(label_beside))); }
lv_obj_t* find_picture_box(lv_obj_t* label_beside) { return lv_obj_get_child(get_top_line(label_beside), 0); }

void open_press_how_to(const exercises::Exercise& press) {
  open_session(with_press(press));
  tap("Shoulder press");
  tap(ui_kit::kIconHowTo);
  settle();
}

const std::string kPressNote = "Bench back at notch 5. Grab the 8 kg pair.";

void open_how_to() {
  const exercises::Exercise press = get_press(kPressNote, true);
  open_press_how_to(press);
  expect_text("How to · Shoulder press");
  tap(ui_kit::kIconClose);
  expect_no_text("How to · Shoulder press");
  tap(ui_kit::kIconHowTo);
  settle();
  expect_text(kPressNote);
  lv_obj_t* note_label = find_layer_label("Note");
  lv_obj_t* steps_label = find_layer_label("Steps");
  lv_obj_t* steps = find_layer_label(exercises::split_steps(press.how).front().text);
  expect(note_label != nullptr && steps_label != nullptr && steps != nullptr, "no NOTE, STEPS or steps in the layer");
  if (has_sim_failure()) return;
  lv_obj_t* box = find_picture_box(note_label);
  const lv_area_t picture = get_area(box);
  expect(lv_area_get_width(&picture) == 122, "the picture is not 120 px in its outline");
  expect(get_area(note_label).x1 > picture.x2, "NOTE is not beside the picture");
  expect(get_area(steps_label).y1 > picture.y2 && get_area(steps_label).x1 == picture.x1,
         "STEPS is not under the picture at full width");
  expect(get_area(steps_label).y1 > get_area(note_label).y1, "STEPS comes before NOTE");
}

void open_how_to_no_note() {
  const exercises::Exercise press = get_press("", true);
  open_press_how_to(press);
  expect(find_layer_label("Note") == nullptr, "a NOTE block without a note");
  lv_obj_t* steps_label = find_layer_label("Steps");
  expect(steps_label != nullptr && find_layer_label(exercises::split_steps(press.how).front().text) != nullptr,
         "no STEPS or steps in the layer");
  if (has_sim_failure()) return;
  expect(get_area(steps_label).x1 > get_area(find_picture_box(steps_label)).x2, "STEPS is not beside the picture");
}

// The longest note and 600 bytes of steps: the body scrolls, the 2 px thumb at its right; scrolled to the end.
void open_how_to_scroll() {
  exercises::Exercise press = get_press(std::string(
      "Bench back at notch 5, seat at 2. Grab the 8 kg pair from the low rack, not the top one. Breathe out on the way "
      "up, every rep."), true);
  std::string how;
  for (int32_t step = 1; how.size() < 520; ++step) {
    how += std::to_string(step) + ". Keep the elbows under the wrists and press straight up, slow on the way down.\n";
  }
  press.how = how.substr(0, how.size() - 1);
  open_press_how_to(press);
  lv_obj_t* steps_label = find_layer_label("Steps");
  expect(steps_label != nullptr, "no STEPS in the layer");
  if (has_sim_failure()) return;
  lv_obj_t* body = lv_obj_get_parent(lv_obj_get_parent(steps_label));
  expect(lv_obj_get_scroll_bottom(body) > 0, "600 bytes of steps fit without a scroll");
  lv_obj_scroll_to_y(body, LV_COORD_MAX, LV_ANIM_OFF);
  settle();
  expect(lv_obj_get_scroll_bottom(body) <= 0, "the body did not scroll to its end");
}

void open_how_to_no_steps() {
  exercises::Exercise press = get_press(kPressNote, true);
  press.how.clear();
  open_press_how_to(press);
  expect_text(kPressNote);
  expect_text("No steps yet. Add them in the web app.");
}

void open_how_to_long_name() {
  exercises::Exercise press = get_press(kPressNote, true);
  press.name = "Seated single arm shoulder press machine";
  open_session(with_press(press));
  lv_obj_send_event(lv_obj_get_child(get_list(), 1), LV_EVENT_CLICKED, nullptr);
  settle();
  tap(ui_kit::kIconHowTo);
  settle();
  // Two lines, so the name's end still shows.
  lv_obj_t* title = find_layer_label("How to · Seated single arm shoulder press machine");
  expect(title != nullptr && lv_obj_get_height(title) == 2 * ui_kit::line_box(ui_kit::Role::button),
         "the long title is not whole on two lines");
  expect_text(kPressNote);
}

void open_how_to_no_picture() {
  const std::string note = "Slow on the way down.";
  open_session(with_shoulder_press(note, false));
  tap("Shoulder press");
  tap(ui_kit::kIconHowTo);
  expect_text(note);
  lv_obj_t* picture = find_under(lv_obj_get_child(lv_screen_active(), -1), [](lv_obj_t* obj) {
    const ui_kit::tags::Tag* tag = ui_kit::tags::get_tag(obj);
    return tag != nullptr && tag->layout_key == "muscle_picture";
  });
  expect(picture != nullptr && lv_obj_get_child_count(picture) == 1, "no muscle icon for the picture");
  if (picture == nullptr) return;
  const lv_area_t icon = get_area(lv_obj_get_child(picture, 0));
  expect(lv_area_get_width(&icon) > 0 && lv_area_get_height(&icon) > 0, "the muscle icon has no size");
}

// A deleted exercise leaves the list of a routine that still names it.
void open_hidden_exercise() {
  exercises::Exercise press;
  for (const exercises::Exercise& seed : exercises::make_seed_exercises()) {
    if (seed.name == "Shoulder press") press = seed;
  }
  press.is_hidden = true;
  journal::Record record = make_newer(press.id, journal::RecordKind::exercise, exercises::encode_exercise_data(press));
  record.is_hidden = true;
  open_session({.extra_records = {record}});
  expect_text("Deadlifts");
  expect_no_text("Shoulder press");
  expect(lv_obj_get_child_count(get_list()) == 6, "the list has not 6 rows");
  check_state("session hidden exercise");
}

}  // namespace

void add_sim_scenarios_session(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "session", open_first);
  add_sim_scenario(scenarios, "session.rest", open_rest);
  add_sim_scenario(scenarios, "session.rest_synced", open_rest_synced);
  add_sim_scenario(scenarios, "session.follow", open_follow);
  add_sim_scenario(scenarios, "session.live_before_pull", open_live_before_pull);
  add_sim_scenario(scenarios, "session.rest_over", open_rest_over);
  add_sim_scenario(scenarios, "session.menu", open_menu_and_undo);
  add_sim_scenario(scenarios, "session.double_tap", open_double_tap);
  add_sim_scenario(scenarios, "session.busy_variant", open_busy_variant);
  add_sim_scenario(scenarios, "session.sync_write", open_sync_write);
  add_sim_scenario(scenarios, "session.journal_unavailable", open_journal_unavailable);
  add_sim_scenario(scenarios, "session.journal_read_only", open_journal_read_only);
  add_sim_scenario(scenarios, "session.other_write", open_other_write);
  add_sim_scenario(scenarios, "session.other_write_tap", open_other_write_tap);
  add_sim_scenario(scenarios, "session.full", open_full);
  add_sim_scenario(scenarios, "session.ended", open_ended);
  add_sim_scenario(scenarios, "session.long_name", open_long_name);
  add_sim_scenario(scenarios, "session.dumbbell", open_dumbbell);
  add_sim_scenario(scenarios, "session.dumbbell_short", open_dumbbell_short);
  add_sim_scenario(scenarios, "session.dumbbell_heavy", open_dumbbell_heavy);
  add_sim_scenario(scenarios, "session.dumbbell_no_handle", open_dumbbell_no_handle);
  add_sim_scenario(scenarios, "session.dumbbell_bare", open_dumbbell_bare);
  add_sim_scenario(scenarios, "session.dumbbell_more", open_dumbbell_more);
  add_sim_scenario(scenarios, "session.dumbbell_more_mid", open_dumbbell_more_tap, 220);
  add_sim_scenario(scenarios, "session.dumbbell_less", open_dumbbell_less);
  add_sim_scenario(scenarios, "session.dumbbell_less_mid", open_dumbbell_less, 60);
  add_sim_scenario(scenarios, "session.dumbbell_swap_mid", open_dumbbell_swap, 60);
  add_sim_scenario(scenarios, "session.dumbbell_swap_on_mid", open_dumbbell_swap, 220);
  add_sim_scenario(scenarios, "session.dumbbell_close_mid", open_dumbbell_close_mid);
  add_sim_scenario(scenarios, "session.howto", open_how_to);
  add_sim_scenario(scenarios, "session.howto_no_note", open_how_to_no_note);
  add_sim_scenario(scenarios, "session.howto_scroll", open_how_to_scroll);
  add_sim_scenario(scenarios, "session.howto_no_steps", open_how_to_no_steps);
  add_sim_scenario(scenarios, "session.howto_long_name", open_how_to_long_name);
  add_sim_scenario(scenarios, "session.howto_no_picture", open_how_to_no_picture);
  add_sim_scenario(scenarios, "session.hidden_exercise", open_hidden_exercise);
}

}  // namespace sim
