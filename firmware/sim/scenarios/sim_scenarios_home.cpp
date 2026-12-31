// HOME (history/ui/home_screen.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   home                      THIS WEEK's big figure, LAST SESSION (3 days: the reminder is due, so its days are in
//                             the warning colour and REMINDER / Train today shows under them), the heat map to the
//                             right margin (22 weeks with the demo) and the split bar; NOT PAIRED
//   home.synced               paired with the sync server: everything sent, SYNCED, on the tab and a page over it
//   home.waiting              paired, the server not reachable: <n> WAITING
//   home.sync_offline         paired, nothing to send, the server not reachable: OFFLINE
//   home.sync_stopped         the server refuses: SYNC STOPPED, a long pill making room for it
//   home.running              a session 12 min old: the pill and the IN PROGRESS bar, both opening the session screen and
//                             HOME coming back; 2 h after its last set both are gone
//   home.follow               another device's session in the server's live message, before any pull: the pill and
//                             IN PROGRESS follow it; the pill opens its routine and variant
//   home.reminder             the heads-up, two days after the last session
//   home.takeover_reminder    the reminder takeover (ReminderTakeover.dc.html `reminder`): 3 DAYS AGO in warn,
//                             REMINDER / TRAIN TODAY, DISMISS, over HOME and its bars; a tap beside DISMISS does nothing
//   home.takeover_heads_up    `heads_up`, two days after the last session: HEADS-UP / TRAIN BY TOMORROW
//   home.takeover_heads_up_long  the longest heads-up line: remind after 30 days, heads-up 28 before, two days on:
//                             TRAIN WITHIN 28 DAYS on one line
//   home.takeover_one_day     remind after 2 days, heads-up 1 before, one day on: 1 DAY AGO (the singular unit)
//   home.takeover_dismissed   DISMISS: HOME with its REMINDER notice under LAST SESSION; the dismissal kept in NVS
//                             `reminder`, so a restart the same day shows no takeover
//   home.empty                no session yet
//   home.no_clock             the clock not set and no link: the setup waits 20 s for the join, then HOME from the
//                             approximate day
//   home.journal_full         no room for a set: the warning
//   home.journal_unavailable  the journal can't be read: the warning; the bar's main part is dim and takes no tap, its
//                             chevron part still opens OTHER ROUTINE (to look)
//   home.other_routine        OTHER ROUTINE's layer (from the bar's chevron part; each other routine's next variant, not
//                             the bar's own), closed by its glyph and opened again
//   home.long_name            a 60-byte routine name: the bar's name and the pill end in …, nothing overlaps
//   home.no_routine_session   a running session whose routine is not here: the pill and the bar (BACK TO SESSION) open
//                             the session screen with what it logged; a set logged there joins it; HOME comes back
//                             when the session ends
//   home.empty_routine        a routine emptied in the editor is neither suggested nor in OTHER ROUTINE (no chevron
//                             part: the one left is the bar's; with a third routine the layer offers only that one)
//   home.notices              every warning's words fit under LAST SESSION's figure (its tallest case), within THIS
//                             WEEK's height, one screen after another; the notice stands where it does under a word
//   home.long_reason          the longest reason (two long group names, 100 days): whole, or its one-group form, never
//                             past the bar's column (12 px before the divider)
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/setup_flow.h"
#include "app/ui/home_view_copy.h"
#include "app_shell/frame.h"
#include "copy/copy.h"
#include "demo/demo_sync_server.h"
#include "demo/demo_ws_client.h"
#include "history/model/home_summary.h"
#include "history/model/training_settings.h"
#include "history/service/training_store.h"
#include "history/ui/home_screen.h"
#include "journal/port/journal_writer.h"
#include "routines/model/routine_record.h"
#include "routines/model/seed_routines.h"
#include "session/model/session_record.h"
#include "suggestion/model/suggestion.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "ui_kit/icons.h"
#include "ui_kit/tokens.h"

namespace sim {
namespace {

// Where HOME's split bar is (its main part), under the takeover.
constexpr lv_point_t kBarPoint{120, 380};

constexpr int64_t kMinuteMs = 60'000;
// The demo journal's first cycle: some 640 records at 50 a push, then the pull, each reply 300 ms away.
constexpr int64_t kFirstSyncMs = 10'000;

bool is_shown(std::string_view text) { return app::find_label_centre(text).has_value(); }

void expect_text(std::string_view text) {
  if (!is_shown(text)) set_sim_scenario_failed("home: no '" + std::string(text) + "'");
}

void expect_no_text(std::string_view text) {
  if (is_shown(text)) set_sim_scenario_failed("home: '" + std::string(text) + "' shows");
}

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("home: " + what);
}

lv_obj_t* get_content() { return lv_obj_get_child(lv_screen_active(), 1); }
lv_obj_t* get_home() { return lv_obj_get_child(get_content(), 0); }

// fill_home's parts: the readouts and the heat map in the first group, the split bar under it.
lv_obj_t* get_readouts() { return lv_obj_get_child(get_home(), 0); }
lv_obj_t* get_heat_map() { return lv_obj_get_child(get_home(), 1); }
lv_obj_t* get_bar() { return lv_obj_get_child(get_content(), 1); }
// The bar's main part, and its chevron part (nullptr without one: no divider and part after the main one).
lv_obj_t* get_bar_row() { return lv_obj_get_child(get_bar(), 1); }
lv_obj_t* get_bar_main() { return lv_obj_get_child(get_bar_row(), 0); }
lv_obj_t* get_bar_more() {
  return lv_obj_get_child_count(get_bar_row()) == 3 ? lv_obj_get_child(get_bar_row(), 2) : nullptr;
}


lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
}

// The status bar shows word at its right end, past the clock and the pill.
void check_status_word(const std::string& word) {
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* bar = lv_obj_get_child(lv_screen_active(), 0);
  const auto centre = app::find_label_centre(word);
  if (!centre) return set_sim_scenario_failed("home: no status word '" + word + "'");
  const lv_area_t at = get_area(lv_obj_get_child(bar, 1));
  expect(centre->x >= at.x1 && centre->x <= at.x2 && centre->y >= at.y1 && centre->y <= at.y2,
         "'" + word + "' is not the status bar's word");
  expect(at.x1 > 240 && at.x2 <= 460, "the status word is at x " + std::to_string(at.x1) + " to " + std::to_string(at.x2));
  if (lv_obj_get_child_count(bar) < 3 || lv_obj_has_flag(lv_obj_get_child(bar, 2), LV_OBJ_FLAG_HIDDEN)) return;
  const lv_area_t pill = get_area(lv_obj_get_child(bar, 2));
  expect(get_area(lv_obj_get_child(bar, 0)).x2 < pill.x1 && pill.x2 < at.x1,
         "the pill overlaps the clock or '" + word + "'");
}

std::string get_waiting_word() {
  return std::to_string(get_sim_journal_writer()->get_last_seq()) + " WAITING";
}

bool has_requested(std::string_view prefix) {
  for (const std::string& line : get_sim_sync_server()->get_request_lines()) {
    if (line.starts_with(prefix)) return true;
  }
  return false;
}

// The squares on the Monday row, counted from the drawn pixels.
void check_heat_map() {
  const lv_area_t map = get_area(get_heat_map());
  const int32_t y = map.y1 + 20 + 5;  // under the month labels, the middle of the first square
  int32_t count = 0;
  int32_t first_x = -1;
  bool is_on_square = false;
  const auto background = lv_color_to_u16(ui_kit::kColorBackground);
  for (int32_t x = map.x1 + 32; x <= map.x2; ++x) {
    const auto pixel = read_sim_pixel(x, y);
    if (!pixel) return;
    const auto drawn = lv_color_to_u16(lv_color_hex(*pixel));
    const bool is_square = drawn != background;
    if (is_square && !is_on_square) {
      ++count;
      if (first_x < 0) first_x = x;
    }
    is_on_square = is_square;
  }
  // As many weeks as fit: the next older one (14 px, or 34 past a month's gap) would cross the right margin; a first
  // month too narrow for its name goes whole (up to two weeks and their gap more).
  expect(count >= 20 && count < history::kHomeHeatWeeks, "the heat map has " + std::to_string(count) + " columns");
  expect(map.x2 > 459 - 34 - 52, "the heat map ends at x " + std::to_string(map.x2) + ", short of the margin");
  expect(first_x >= 44, "the first square is at x " + std::to_string(first_x));
}

// Every square of the map, a column of 7 per week shown, is the empty colour or not there yet (the background).
void check_heat_map_empty() {
  const lv_area_t map = get_area(get_heat_map());
  const auto background = lv_color_to_u16(ui_kit::kColorBackground);
  const auto is_background = [&](std::optional<uint32_t> pixel) {
    return pixel && lv_color_to_u16(lv_color_hex(*pixel)) == background;
  };
  const auto empty = read_sim_pixel(map.x1 + 32 + 5, map.y1 + 25);
  expect(!is_background(empty), "no first square on the heat map");
  std::vector<int32_t> columns;  // each square's left edge, from the Monday row
  bool is_on_square = false;
  for (int32_t x = map.x1 + 32; x <= map.x2; ++x) {
    const bool is_square = !is_background(read_sim_pixel(x, map.y1 + 25));
    if (is_square && !is_on_square) columns.push_back(x);
    is_on_square = is_square;
  }
  expect(columns.size() >= 20, "the empty heat map has " + std::to_string(columns.size()) + " columns");
  for (const int32_t x : columns) {
    for (int32_t row = 0; row < 7; ++row) {
      const auto pixel = read_sim_pixel(x + 5, map.y1 + 25 + row * 14);
      expect(pixel == empty || is_background(pixel),
             "a square of an empty heat map is lit at x " + std::to_string(x) + ", row " + std::to_string(row));
    }
  }
}

// LAST SESSION's label starts where a heat-map month's label does (DESIGN-LANGUAGE "Home screen").
void check_last_on_month() {
  lv_obj_t* last = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(get_readouts(), 1), 0), 0);
  const int32_t x = get_area(last).x1;
  lv_obj_t* map = get_heat_map();
  bool is_on_month = false;
  for (uint32_t index = 0; index < lv_obj_get_child_count(map); ++index) {
    const lv_area_t label = get_area(lv_obj_get_child(map, static_cast<int32_t>(index)));
    is_on_month = is_on_month || (label.y1 == get_area(map).y1 && label.x1 == x);
  }
  expect(is_on_month, "LAST SESSION starts at x " + std::to_string(x) + ", on no month of the heat map");
}

// The notice's label under LAST SESSION: its top.
int32_t get_notice_top() {
  lv_obj_t* side = lv_obj_get_child(get_readouts(), 1);
  if (lv_obj_get_child_count(side) < 2) return -1;
  return get_area(lv_obj_get_child(lv_obj_get_child(side, 1), 0)).y1;
}

void open_home() {
  start_sim_app({});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home layout");
  lv_obj_t* week = lv_obj_get_child(get_readouts(), 0);
  for (uint32_t index = 0; index < 2; ++index) {
    const lv_area_t area = get_area(lv_obj_get_child(week, static_cast<int32_t>(index)));
    expect(area.x1 == 20, "a week readout starts at x " + std::to_string(area.x1));
  }
  // The bar spans the screen, under_bar above the tab bar; the heat map stays inside the margins.
  const lv_area_t bar = get_area(get_bar());
  const lv_area_t tabs = get_area(app_shell::get_frame_tab_bar(get_content()));
  expect(bar.x1 == 0 && bar.x2 == 479, "the bar spans x " + std::to_string(bar.x1) + " to " + std::to_string(bar.x2));
  expect(bar.y2 + 1 + ui_kit::gap(ui_kit::Gap::under_bar) == tabs.y1, "the bar ends at y " + std::to_string(bar.y2) + ", the tab bar starts at " +
                                    std::to_string(tabs.y1));
  const lv_area_t map = get_area(get_heat_map());
  expect(map.x1 == 20 && map.x2 <= 459, "the heat map spans x " + std::to_string(map.x1) + " to " + std::to_string(map.x2));
  check_heat_map();
  check_last_on_month();
  expect_text("This week");
  expect_text("Last session");
  expect_text("Next");
  expect_text("Routine B");
  expect_text("B1");
  expect_no_text("3 days without training");  // the days are LAST SESSION's, in the warning colour
  expect(get_bar_more() != nullptr, "the bar has no chevron part");
  expect(find_sim_tap_target("Routine B") == get_bar_main(), "the routine's name is not the bar's main part");
  check_status_word("NOT PAIRED");
  expect(get_sim_sync_server()->get_request_lines().empty(), "a device that isn't paired asked the server");
}

// Another device's session, in the server's live message before any pull: the pill and the bar follow it, and the
// pill opens its routine and variant (review I5).
void open_follow() {
  start_sim_app({.sync = {.is_paired = true}});
  advance_sim_app(kFirstSyncMs);
  check_status_word("SYNCED");
  expect_no_text("In progress");  // no session runs before the live message
  demo::DemoWsClient& socket = *get_sim_changes_socket();
  expect(socket.is_started, "the changes channel did not connect");
  if (has_sim_failure()) return;
  socket.open();
  const history::TrainingState& state = get_sim_training()->get_state();
  const routines::Routine* routine = nullptr;
  for (const routines::Routine& candidate : state.routines) {
    if (candidate.name == "Routine A") routine = &candidate;
  }
  expect(routine != nullptr && !routine->entries.empty(), "no Routine A");
  if (has_sim_failure()) return;
  const int64_t now_ms = get_sim_unix_ms();
  const int64_t logged_ms = now_ms - 3 * 60'000;
  const demo::DemoSyncServer& server = *get_sim_sync_server();
  const std::string ipad_set = "5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e";
  socket.deliver(R"({"type":"live","db_id":")" + server.get_db_id() + R"(","change_no":)" +
                 std::to_string(server.get_last_change_no() + 2) + R"(,"server_time_ms":)" + std::to_string(now_ms) +
                 R"(,"session":{"id":"55555555555555555555555555555555","twins":[],"routine_id":")" +
                 routine->id.to_hex() + R"(","variant":2,"started_at_ms":)" + std::to_string(logged_ms - 60'000) +
                 R"(,"ends_at_ms":)" + std::to_string(logged_ms + 7'200'000) + R"(,"last_set":{"id":")" + ipad_set +
                 R"(","exercise_id":")" + routine->entries.front().exercise_id.to_hex() + R"(","logged_at_ms":)" +
                 std::to_string(logged_ms) + R"(},"rest":null,"next":{"exercise_id":")" +
                 routine->entries.front().exercise_id.to_hex() + R"(","set_no":2}}})");
  advance_sim_app(100);
  lv_obj_update_layout(lv_screen_active());
  const std::string pill = "Routine A · " + routines::get_variant_tag(*routine, 1);
  expect_text(pill);
  expect_text("In progress");
  check_tab_layout("home follow layout");
  if (!tap_sim_text(pill)) return;
  advance_sim_app(100);
  // The session screen on the shown routine and variant: its tag is the selected one, HOME's tab gone.
  expect_text(routines::get_variant_tag(*routine, 1));
  expect_no_text("In progress");
  // Back on HOME for the shot: still the shown session.
  if (!tap_sim_text(copy::get_copy(copy::CopyId::tab_home, copy::Language::en))) return;
  advance_sim_app(100);
  expect_text(pill);
  expect_text("In progress");
}

void open_running() {
  start_sim_app({.running_minutes_ago = 12, .sync = {.is_paired = true}});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home running layout");
  expect_text("Routine B · B1");
  expect_text("In progress");
  expect_text("Routine B");
  expect(get_bar_more() == nullptr, "the IN PROGRESS bar has a chevron part");
  lv_obj_t* bar = lv_obj_get_child(lv_screen_active(), 0);
  expect(lv_obj_get_child_count(bar) == 3, "the status bar holds no pill");
  if (lv_obj_get_child_count(bar) != 3) return;
  const lv_area_t pill = get_area(lv_obj_get_child(bar, 2));
  expect(std::abs(pill.x1 + pill.x2 - 479) <= 1, "the pill is not centred: x " + std::to_string(pill.x1));
  advance_sim_app(kFirstSyncMs);
  check_status_word("SYNCED");
  // The pill takes a finger below the 32 px bar.
  lv_point_t below{240, 36};
  expect(lv_indev_search_obj(lv_screen_active(), &below) == lv_obj_get_child(bar, 2), "no touch under the pill");

  // The pill and the bar open the session screen; ‹ HOME comes back, the session still running.
  const std::string home = std::string(copy::get_copy(copy::CopyId::tab_home, copy::Language::en));
  const auto open_and_return = [&home](std::string_view word) {
    if (!tap_sim_text(word)) return false;
    advance_sim_app(100);
    expect_text("Set 2 of 3");
    if (!tap_sim_text(home)) return false;
    advance_sim_app(100);
    expect_text("In progress");
    expect_text("Routine B · B1");
    return true;
  };
  if (!open_and_return("Routine B · B1")) return;
  if (!open_and_return("Routine B")) return;
  // Every tab has the pill.
  if (!tap_sim_text(copy::get_copy(copy::CopyId::tab_stats, copy::Language::en))) return;
  advance_sim_app(100);
  if (!open_and_return("Routine B · B1")) return;
  // The session ends 2 h after its last set: no tap, the pill goes and the card says NEXT.
  advance_sim_app(108 * kMinuteMs);
  lv_obj_update_layout(lv_screen_active());
  expect_no_text("Routine B · B1");
  expect_text("Next");
  expect(get_bar_more() != nullptr, "the NEXT bar has no chevron part");
  int32_t opened = 0;
  for (const std::string& line : get_sim_app_log()) opened += line == "app: open session B B1" ? 1 : 0;
  expect(opened == 3, "the pill and the bar asked for the session " + std::to_string(opened) + " times, not 3");
  // The shot: the running state again.
  start_sim_app({.running_minutes_ago = 12, .sync = {.is_paired = true}});
  advance_sim_app(kFirstSyncMs);
}

void open_reminder() {
  start_sim_app({.last_session_days_ago = 2});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home reminder layout");
  expect_text("Heads-up");
  expect_text("Train by tomorrow");
}

// The reminder takeover over HOME (GLOSSARY "Reminder takeover").
// (The days and their unit are one mixed line, not a label to find: the shot shows them.)
void open_takeover(const AppStart& start, std::string_view kind, std::string_view message) {
  start_sim_app(start);
  lv_obj_update_layout(lv_layer_top());
  expect_text("DISMISS");
  expect_text(kind);
  expect_text(message);
  expect_text("LAST SESSION");
}

void open_takeover_reminder() {
  open_takeover({.has_reminder_takeover = true}, "REMINDER", "TRAIN TODAY");
  // A press beside DISMISS (on the open split bar's place) does nothing: the takeover stays, no session opens.
  lv_point_t point = kBarPoint;
  lv_obj_t* hit = lv_indev_search_obj(lv_layer_top(), &point);
  if (hit == nullptr) return set_sim_scenario_failed("home: the takeover does not take a press beside DISMISS");
  lv_obj_send_event(hit, LV_EVENT_CLICKED, nullptr);
  advance_sim_app(500);
  expect_text("DISMISS");
  for (const std::string& line : get_sim_app_log()) {
    if (line.starts_with("app: open session")) set_sim_scenario_failed("home: a session opened from under the takeover");
  }
}

void open_takeover_heads_up() {
  open_takeover({.last_session_days_ago = 2, .has_reminder_takeover = true}, "HEADS-UP", "TRAIN BY TOMORROW");
}

// The settings record with these reminder days (a newer version of the seed's `settings/main`).
journal::Record make_reminder_settings(int32_t remind_after_days, int32_t heads_up_days) {
  history::TrainingSettings settings = history::make_seed_settings();
  settings.remind_after_days = remind_after_days;
  settings.heads_up_days = heads_up_days;
  journal::Record record;
  record.id = settings.id;
  record.kind = journal::RecordKind::settings;
  record.changed_at_ms = 1;
  record.data = history::encode_settings_data(settings);
  return record;
}

void open_takeover_heads_up_long() {
  open_takeover({.last_session_days_ago = 2, .extra_records = {make_reminder_settings(30, 28)},
                 .has_reminder_takeover = true},
                "HEADS-UP", "TRAIN WITHIN 28 DAYS");
}

void open_takeover_one_day() {
  open_takeover({.last_session_days_ago = 1, .extra_records = {make_reminder_settings(2, 1)},
                 .has_reminder_takeover = true},
                "HEADS-UP", "TRAIN BY TOMORROW");
}

void open_takeover_dismissed() {
  const AppStart start{.has_reminder_takeover = true};
  start_sim_app(start);
  if (!tap_sim_text("DISMISS")) return set_sim_scenario_failed("home: no DISMISS to tap");
  advance_sim_app(500);
  lv_obj_update_layout(lv_screen_active());
  expect_no_text("DISMISS");
  expect_text("Reminder");  // HOME's notice stays
  expect_text("Train today");
  shared::KvStore* store = get_sim_reminder_store();
  const shared::Result<std::string> kept =
      store != nullptr ? store->read_string("dismissed") : shared::Result<std::string>(std::string());
  if (!kept || *kept != "2026-12-24 reminder") set_sim_scenario_failed("home: the dismissal is not kept");
  AppStart again = start;
  again.keeps_stores = true;
  start_sim_app(again);  // a restart the same day
  lv_obj_update_layout(lv_screen_active());
  expect_no_text("DISMISS");
  check_tab_layout("home takeover dismissed layout");
}

void open_empty() {
  start_sim_app({.history = AppStart::History::none});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home empty layout");
  expect_text("None yet");
  expect_text("Routine A");
  expect_text("A1");
  expect_no_text("Next in rotation");  // NEXT says it already
  check_heat_map_empty();
}

void open_no_clock() {
  start_sim_app({.has_wifi = false, .is_clock_set = false});
  // The setup gives the saved network its join timeout first, clock or no clock.
  advance_sim_app(app::kJoinTimeoutMs);
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home no clock layout");
  expect_text("This week");
  // The approximate day is the build floor's, Thursday 24 December (journal::kBuildFloorUnixMs): the demo's Monday
  // session is this week's one.
  expect_text("3 DAYS AGO");
  expect_text("1 / 2");
}

void open_journal_full() {
  // No history: a journal that is full, not one that could not be made.
  start_sim_app({.history = AppStart::History::none, .is_journal_full = true});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home journal full layout");
  expect_text("Storage");
  expect_text("Log full. New sets can't be saved");
}

void open_journal_unavailable() {
  start_sim_app({.is_journal_unavailable = true});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home journal unavailable layout");
  expect_text("Can't read the log. Nothing was erased");
  expect(!lv_obj_has_flag(get_bar_main(), LV_OBJ_FLAG_CLICKABLE), "the bar takes a tap without a journal");
  // OTHER ROUTINE still opens a session screen, to look (session.journal_unavailable).
  expect(get_bar_more() != nullptr && lv_obj_has_flag(get_bar_more(), LV_OBJ_FLAG_CLICKABLE),
         "the chevron part takes no tap without a journal");
}

// A label under obj whose words are text.
bool has_label(lv_obj_t* obj, std::string_view text) {
  if (lv_obj_check_type(obj, &lv_label_class) && lv_label_get_text(obj) == text) return true;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (has_label(lv_obj_get_child(obj, static_cast<int32_t>(index)), text)) return true;
  }
  return false;
}

// The first label under obj that was cut (LVGL writes the dots into its text).
lv_obj_t* find_cut_label(lv_obj_t* obj) {
  if (lv_obj_check_type(obj, &lv_label_class) && std::string_view(lv_label_get_text(obj)).ends_with("\xE2\x80\xA6")) return obj;
  for (uint32_t index = 0; index < lv_obj_get_child_count(obj); ++index) {
    if (lv_obj_t* found = find_cut_label(lv_obj_get_child(obj, static_cast<int32_t>(index)))) return found;
  }
  return nullptr;
}

// Routine B with `change` made to it.
journal::Record make_newer_b(const std::function<void(routines::Routine&)>& change) {
  routines::Routine routine;
  for (const routines::Routine& seed : routines::make_seed_routines()) {
    if (seed.short_name == "B") routine = seed;
  }
  change(routine);
  journal::Record record;
  record.id = routine.id;
  record.kind = journal::RecordKind::routine;
  record.changed_at_ms = 1;
  record.data = routines::encode_routine_data(routine);
  return record;
}

void open_synced() {
  start_sim_app({.sync = {.is_paired = true}});
  advance_sim_app(kFirstSyncMs);
  check_tab_layout("home synced layout");
  check_status_word("SYNCED");
  const journal::JournalWriter& writer = *get_sim_journal_writer();
  expect(writer.get_last_seq() > 0 && writer.get_sync_marks().acked_seq == writer.get_last_seq(),
         "acked " + std::to_string(writer.get_sync_marks().acked_seq) + " of " + std::to_string(writer.get_last_seq()));
  expect(has_requested("POST /api/v1/sync") && has_requested("GET /api/v1/changes"), "no push or no pull");
  // A page over a tab has the word too, and a change reaches it there: a record the server can't be told about.
  if (!tap_sim_text(copy::get_copy(copy::CopyId::tab_settings, copy::Language::en))) return;
  advance_sim_app(100);
  lv_obj_update_layout(lv_screen_active());
  lv_obj_t* list = lv_obj_get_child(get_content(), 0);  // the CONNECTIONS rows are below the fold
  lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
  if (!tap_sim_text("Wi-Fi")) return;
  advance_sim_app(100);
  expect_text("SYNCED");
  get_sim_sync_server()->is_reachable = false;
  get_sim_training()->save({make_newer_b([](routines::Routine& routine) { routine.name = "Pull day"; })},
                           [](shared::Result<void> saved) { expect(saved.has_value(), "the routine was not saved"); });
  // The outbox check, 30 s after the start: before the minute's tick redraws the bar.
  advance_sim_app(30'000);
  expect_text("1 WAITING");
  start_sim_app({.sync = {.is_paired = true}});  // the shot
  advance_sim_app(kFirstSyncMs);
  check_status_word("SYNCED");
}

void open_waiting() {
  start_sim_app({.sync = {.is_paired = true, .is_reachable = false}});
  check_tab_layout("home waiting layout");
  expect(get_sim_journal_writer()->get_last_seq() > 0, "the demo journal is empty");
  check_status_word(get_waiting_word());
  advance_sim_app(3'000);
  check_status_word(get_waiting_word());
}

void open_sync_offline() {
  start_sim_app({.sync = {.is_paired = true, .is_reachable = false, .is_acked = true}});
  advance_sim_app(3'000);
  check_tab_layout("home sync offline layout");
  check_status_word("OFFLINE");
}

void open_sync_stopped() {
  start_sim_app({.running_minutes_ago = 12,
                 .extra_records = {make_newer_b([](routines::Routine& routine) {
                   routine.name = "Posterior chain, shoulders and grip work with calves at last";
                 })},
                 .settle_ms = 0,
                 .sync = {.is_paired = true}});
  get_sim_sync_server()->fail_next(1, 400);
  advance_sim_app(6'000);
  check_tab_layout("home sync stopped layout");
  check_status_word("SYNC STOPPED");
}

void open_long_name() {
  const std::string name = "Posterior chain, shoulders and grip work with calves at last";
  expect(name.size() == 60, "the name is " + std::to_string(name.size()) + " bytes");
  start_sim_app({.running_minutes_ago = 12,
                 .extra_records = {make_newer_b([&name](routines::Routine& routine) { routine.name = name; })}});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home long name layout");
  lv_obj_t* title = find_cut_label(get_bar());
  expect(title != nullptr, "the bar's name is not cut");
  lv_obj_t* bar = lv_obj_get_child(lv_screen_active(), 0);
  expect(lv_obj_get_child_count(bar) == 3, "the status bar holds no pill");
  if (title == nullptr || lv_obj_get_child_count(bar) != 3) return;
  lv_obj_t* pill = lv_obj_get_child(bar, 2);
  expect(find_cut_label(pill) != nullptr, "the pill's words are not cut");
  // The tag stays beside the name, inside the bar's margin; the pill between the clock and the status word.
  const lv_area_t tag = get_area(lv_obj_get_child(lv_obj_get_parent(title), 1));
  expect(get_area(title).x2 < tag.x1 && tag.x2 <= 459, "the name overlaps its tag or passes the margin");
  const lv_area_t at = get_area(pill);
  expect(get_area(lv_obj_get_child(bar, 0)).x2 < at.x1 && at.x2 < get_area(lv_obj_get_child(bar, 1)).x1,
         "the pill overlaps the clock or the status word");
}

// The running session's routine as a web-made one is until it arrives: the record names a routine not here.
void open_no_routine_session() {
  start_sim_app({.running_minutes_ago = 12});
  history::TrainingStore& training = *get_sim_training();
  session::Session running = *training.get_state().find_session(training.get_state().sets.back().session_id);
  running.routine_id = journal::RecordId::parse_hex("0123456789abcdef0123456789abcdef");
  journal::Record record;
  record.id = running.id;
  record.kind = journal::RecordKind::session;
  record.changed_at_ms = running.started_at_ms + 60 * kMinuteMs;
  record.data = session::encode_session_data(running);
  training.save({record}, [](shared::Result<void> saved) { expect(saved.has_value(), "the session was not saved"); });
  advance_sim_app(100);
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home no routine session layout");
  expect_text("In progress");
  expect_text("Back to session");  // the pill's words, and the bar's name line
  expect(lv_obj_has_flag(get_bar_main(), LV_OBJ_FLAG_CLICKABLE), "the bar takes no tap");
  lv_obj_t* bar = lv_obj_get_child(lv_screen_active(), 0);
  expect(lv_obj_get_child_count(bar) == 3 && lv_obj_has_flag(lv_obj_get_child(bar, 2), LV_OBJ_FLAG_CLICKABLE),
         "the pill takes no tap");
  if (has_sim_failure()) return;
  // The pill opens the session screen with what the session logged; a set logged there joins the session.
  const std::string log_next = std::string(copy::get_copy(copy::CopyId::log_set, copy::Language::en));
  const auto log_word = [&log_next](int32_t number) {
    std::string word = log_next;
    word.replace(word.find("{0}"), 3, std::to_string(number));
    return word;
  };
  if (!tap_sim_text("Back to session")) return;
  advance_sim_app(100);
  expect_text(log_word(2));
  check_text_layout("home no routine session screen");
  if (!has_sim_failure()) check_layout_system("home no routine session screen");
  const size_t set_count = training.get_state().sets.size();
  if (!tap_sim_text(log_word(2))) return;
  advance_sim_app(3000);
  const auto& sets = training.get_state().sets;
  expect(sets.size() == set_count + 1 && sets.back().session_id == running.id,
         "the set logged without the routine did not join the running session");
  expect_text(log_word(3));
  // The bar opens it too; ‹ HOME comes back.
  const std::string home = std::string(copy::get_copy(copy::CopyId::tab_home, copy::Language::en));
  if (!tap_sim_text(home)) return;
  advance_sim_app(100);
  if (!tap_sim_text("In progress")) return;
  advance_sim_app(100);
  expect_text(log_word(3));
  if (!tap_sim_text(home)) return;
  advance_sim_app(100);
  expect_text("In progress");
  // Open on the session screen when the session ends (the gap passes): with nothing left to log, HOME comes back
  // instead of a list whose LOG does nothing.
  if (!tap_sim_text("Back to session")) return;
  advance_sim_app(100);
  expect_text(log_word(3));
  advance_sim_app(121 * kMinuteMs);
  expect_no_text(log_word(3));  // the session screen is gone
  expect_text("Next");
}

// Routine A as a third routine, Routine C, outside the rotation.
journal::Record make_routine_c() {
  routines::Routine routine;
  for (const routines::Routine& seed : routines::make_seed_routines()) {
    if (seed.short_name == "A") routine = seed;
  }
  routine.id = *journal::RecordId::parse_hex("c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0c0");
  routine.name = "Routine C";
  routine.short_name = "C";
  journal::Record record;
  record.id = routine.id;
  record.kind = journal::RecordKind::routine;
  record.changed_at_ms = 1;
  record.data = routines::encode_routine_data(routine);
  return record;
}

void open_empty_routine() {
  const auto empty_b = make_newer_b([](routines::Routine& routine) {
    routine.entries.clear();
    routine.variants.clear();
  });
  start_sim_app({.extra_records = {empty_b}});
  lv_obj_update_layout(lv_screen_active());
  expect_text("Routine A");
  // Routine A is the bar's own, and the emptied one can't be started: no OTHER ROUTINE.
  expect(get_bar_more() == nullptr, "OTHER ROUTINE offers the empty routine");
  // With a third routine the layer opens: it offers Routine C, never the emptied B nor the bar's own A.
  start_sim_app({.extra_records = {empty_b, make_routine_c()}});
  if (!tap_sim_text(ui_kit::kIconExpandMore)) return;
  advance_sim_app(100);
  lv_obj_t* layer = lv_obj_get_child(lv_screen_active(), -1);
  expect(has_label(layer, "Routine C"), "Routine C is not offered");
  expect(!has_label(layer, "Routine B"), "the emptied routine is offered");
  expect(!has_label(layer, "Routine A"), "the bar's own routine is offered");
  start_sim_app({.extra_records = {empty_b}});  // the shot
}

// The longest reason: two groups with the longest names, rested 100 days. Our words are never cut: it fits beside
// NEXT whole, or its one-group form does, before the chevron part.
void open_long_reason() {
  start_sim_app({});
  const history::TrainingState& state = get_sim_training()->get_state();
  // A day later: no session runs, so the bar is NEXT's.
  const int64_t now_ms = state.sets.back().logged_at_ms + 24 * 60 * kMinuteMs;
  suggestion::Suggestion longest = *suggestion::suggest_next(state, now_ms);
  longest.reason = suggestion::Reason::rested;
  longest.rested_groups = {exercises::MuscleGroup::core, exercises::MuscleGroup::hamstrings};
  longest.rested_days = 100;
  history::ui::HomeView view = app::ui::make_home_view(history::make_home_summary(state, {now_ms, false}), longest, {},
                                                       get_sim_training()->get_status(), state);
  view.on_action = [] {};
  view.on_other = [] {};
  lv_obj_t* content = app_shell::make_frame({.clock_text = "09:41"});
  history::ui::fill_home(content, view);
  lv_obj_t* old = lv_screen_active();
  lv_screen_load(lv_obj_get_screen(content));
  lv_obj_delete(old);
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home long reason layout");
  expect_text("Next");
  const bool is_whole = is_shown(view.card->detail);
  expect(is_whole || is_shown(view.card->short_detail), "no reason shows");
  if (has_sim_failure()) return;
  const auto centre = app::find_label_centre(is_whole ? view.card->detail : view.card->short_detail);
  // The column the bar lays out to: the main part less its 12 px before the divider.
  lv_obj_t* column = lv_obj_get_child(get_bar_main(), 0);
  const lv_area_t detail = get_area(lv_obj_get_child(lv_obj_get_child(column, 0), 1));
  expect(centre.has_value() && detail.x2 <= get_area(column).x2,
         "the reason ends at x " + std::to_string(detail.x2) + ", past the column's edge at " +
             std::to_string(get_area(column).x2));
  check_text_layout("home long reason");
  if (!has_sim_failure()) check_layout_system("home long reason");
}

void open_other_routine() {
  start_sim_app({});
  if (!tap_sim_text(ui_kit::kIconExpandMore)) return;
  advance_sim_app(100);
  // The bar's own Routine B is no other one.
  lv_obj_t* layer = lv_obj_get_child(lv_screen_active(), -1);
  expect(has_label(layer, "Routine A") && has_label(layer, "A2"), "Routine A is not offered with A2");
  expect(!has_label(layer, "Routine B"), "the bar's own routine is offered");
  if (!tap_sim_text(ui_kit::kIconClose)) return;
  advance_sim_app(100);
  expect_no_text("Routine A");
  if (!tap_sim_text(ui_kit::kIconExpandMore)) return;
  advance_sim_app(100);
  if (!tap_sim_text("Routine A")) return;
  advance_sim_app(100);
  expect_no_text("Routine A");
  bool is_opened = false;
  for (const std::string& line : get_sim_app_log()) is_opened = is_opened || line.starts_with("app: open session A A");
  expect(is_opened, "a tap on Routine A did not ask for its session");
  expect_text("Front squats");
  if (!tap_sim_text("HOME")) return;
  advance_sim_app(100);
  if (!tap_sim_text(ui_kit::kIconExpandMore)) return;  // the shot
  advance_sim_app(100);
}

void open_notices() {
  start_sim_app({});
  const history::TrainingState& state = get_sim_training()->get_state();
  const int64_t now_ms = state.sets.back().logged_at_ms + 3 * 24 * 60 * kMinuteMs;
  constexpr int64_t kTotal = 4 * 1024 * 1024;
  using journal::JournalState;
  using reminder::Notice;
  const std::pair<journal::JournalStatus, reminder::ReminderView> cases[] = {
      {{JournalState::read_only, 0, kTotal}, {}},
      {{JournalState::ok, kTotal, kTotal}, {}},
      {{JournalState::ok, kTotal * 9 / 10, kTotal}, {}},
      {{JournalState::unavailable, 0, 0}, {}},
      {{JournalState::ok, 0, kTotal}, {Notice::reminder, 100, 0}},
      {{JournalState::ok, 0, kTotal}, {Notice::heads_up, 2, 7}},
  };
  for (const auto& [status, due] : cases) {
    // days_since_last 0: LAST SESSION is a word; 3: a figure (44 px), the tallest, against THIS WEEK's height. The
    // notice keeps one place either way; the figure's screen is checked and kept.
    int32_t word_notice_top = -1;
    std::string name;
    for (const int32_t days : {0, 3}) {
      history::HomeSummary summary = history::make_home_summary(state, {now_ms, false});
      summary.days_since_last = days;
      // With the suggestion's bar under it, so a warning too tall pushes the heat map onto it.
      const history::ui::HomeView view =
          app::ui::make_home_view(summary, suggestion::suggest_next(state, now_ms), due, status, state);
      name = view.notice->text;
      lv_obj_t* content = app_shell::make_frame({.clock_text = "09:41"});
      history::ui::fill_home(content, view);
      lv_obj_t* old = lv_screen_active();
      lv_screen_load(lv_obj_get_screen(content));
      lv_obj_delete(old);
      lv_obj_update_layout(lv_screen_active());
      if (days == 0) word_notice_top = get_notice_top();
    }
    if (get_notice_top() != word_notice_top) {
      set_sim_scenario_failed("home: '" + name + "' is at y " + std::to_string(word_notice_top) + " under a word, " +
                              std::to_string(get_notice_top()) + " under a figure");
    }
    check_last_on_month();
    check_tab_layout(name.c_str());
    // The notice under LAST SESSION stays within THIS WEEK's height: the heat map never moves.
    const lv_area_t week = get_area(lv_obj_get_child(get_readouts(), 0));
    const lv_area_t readouts = get_area(get_readouts());
    if (readouts.y2 != week.y2) {
      set_sim_scenario_failed("home: '" + name + "' makes the readouts end at y " + std::to_string(readouts.y2) +
                              ", not " + std::to_string(week.y2));
    }
    const lv_area_t map = get_area(get_heat_map());
    const lv_area_t bar = get_area(get_bar());
    if (map.y2 + ui_kit::gap(ui_kit::Gap::under_header) > bar.y1) {
      set_sim_scenario_failed("home: '" + name + "' ends the heat map at y " + std::to_string(map.y2) +
                              ", the bar starts at " + std::to_string(bar.y1));
    }
    if (!has_sim_failure()) check_text_layout(name);
    if (!has_sim_failure()) check_layout_system(name);
    if (has_sim_failure()) return;
  }
}

}  // namespace

void add_sim_scenarios_home(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "home", open_home);
  add_sim_scenario(scenarios, "home.synced", open_synced);
  add_sim_scenario(scenarios, "home.waiting", open_waiting);
  add_sim_scenario(scenarios, "home.sync_offline", open_sync_offline);
  add_sim_scenario(scenarios, "home.sync_stopped", open_sync_stopped);
  add_sim_scenario(scenarios, "home.running", open_running);
  add_sim_scenario(scenarios, "home.follow", open_follow);
  add_sim_scenario(scenarios, "home.reminder", open_reminder);
  add_sim_scenario(scenarios, "home.takeover_reminder", open_takeover_reminder);
  add_sim_scenario(scenarios, "home.takeover_heads_up", open_takeover_heads_up);
  add_sim_scenario(scenarios, "home.takeover_heads_up_long", open_takeover_heads_up_long);
  add_sim_scenario(scenarios, "home.takeover_one_day", open_takeover_one_day);
  add_sim_scenario(scenarios, "home.takeover_dismissed", open_takeover_dismissed);
  add_sim_scenario(scenarios, "home.empty", open_empty);
  add_sim_scenario(scenarios, "home.no_clock", open_no_clock);
  add_sim_scenario(scenarios, "home.journal_full", open_journal_full);
  add_sim_scenario(scenarios, "home.journal_unavailable", open_journal_unavailable);
  add_sim_scenario(scenarios, "home.other_routine", open_other_routine);
  add_sim_scenario(scenarios, "home.long_name", open_long_name);
  add_sim_scenario(scenarios, "home.no_routine_session", open_no_routine_session);
  add_sim_scenario(scenarios, "home.empty_routine", open_empty_routine);
  add_sim_scenario(scenarios, "home.notices", open_notices);
  add_sim_scenario(scenarios, "home.long_reason", open_long_reason);
}

}  // namespace sim
