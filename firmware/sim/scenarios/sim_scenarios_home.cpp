// HOME (history/ui/home_screen.h) in the real app on the demo journal (Thursday 24 December, 09:41):
//   home                      the readouts, the heat map and the next routine's card
//   home.running              a session 12 min old: the pill and IN PROGRESS, both opening the session screen and
//                             HOME coming back; 2 h after its last set both are gone
//   home.reminder             the heads-up, two days after the last session
//   home.empty                no session yet
//   home.no_clock             the clock not set and no link: HOME at once, from the approximate day
//   home.journal_full         no room for a set: the warning
//   home.journal_unavailable  the journal can't be read: the warning, and no session can be opened
//   home.other_routine        OTHER ROUTINE's layer, closed by its glyph and opened again
//   home.notices              every warning's words fit beside the readouts, one screen after another
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/setup_flow.h"
#include "app/ui/home_view_copy.h"
#include "app_shell/frame.h"
#include "copy/copy.h"
#include "history/model/home_summary.h"
#include "history/service/training_store.h"
#include "history/ui/home_screen.h"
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

constexpr int64_t kMinuteMs = 60'000;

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

// fill_home's parts: the readouts and the heat map in the first group, the card under them.
lv_obj_t* get_readouts() { return lv_obj_get_child(lv_obj_get_child(get_home(), 0), 0); }
lv_obj_t* get_heat_map() { return lv_obj_get_child(lv_obj_get_child(get_home(), 0), 1); }
lv_obj_t* get_card() { return lv_obj_get_child(get_home(), 1); }

// The action button: the last one in the card's foot.
lv_obj_t* find_action() {
  lv_obj_t* card = get_card();
  lv_obj_t* buttons = lv_obj_get_child(card, -1);
  return lv_obj_get_child(buttons, -1);
}

lv_area_t get_area(lv_obj_t* obj) {
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  return area;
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
  expect(count == 16, "the heat map has " + std::to_string(count) + " columns, not 16");
  expect(first_x >= 44, "the first square is at x " + std::to_string(first_x));
}

// Every square of the map is the empty colour or not there yet.
void check_heat_map_empty() {
  const lv_area_t map = get_area(get_heat_map());
  const auto first = read_sim_pixel(map.x1 + 32 + 5, map.y1 + 25);
  for (int32_t row = 0; row < 7; ++row) {
    const auto pixel = read_sim_pixel(map.x1 + 32 + 5, map.y1 + 25 + row * 14);
    expect(pixel == first, "a square of an empty heat map is lit");
  }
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
  const lv_area_t card = get_area(get_card());
  expect(card.x2 == 459, "the card ends at x " + std::to_string(card.x2));
  check_heat_map();
  expect_text("This week");
  expect_text("Last session");
  expect_text("Open B1");
  expect_text("Other routine");
}

void open_running() {
  start_sim_app({.running_minutes_ago = 12});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home running layout");
  expect_text("Routine B · B1");
  expect_text("In progress");
  expect_text("Back to session");
  expect_no_text("Other routine");
  lv_obj_t* bar = lv_obj_get_child(lv_screen_active(), 0);
  expect(lv_obj_get_child_count(bar) == 3, "the status bar holds no pill");
  if (lv_obj_get_child_count(bar) != 3) return;
  const lv_area_t pill = get_area(lv_obj_get_child(bar, 2));
  expect(std::abs(pill.x1 + pill.x2 - 479) <= 1, "the pill is not centred: x " + std::to_string(pill.x1));
  // The pill takes a finger below the 32 px bar.
  lv_point_t below{240, 36};
  expect(lv_indev_search_obj(lv_screen_active(), &below) == lv_obj_get_child(bar, 2), "no touch under the pill");

  // The pill and the button open the session screen; ‹ HOME comes back, the session still running.
  const std::string home = std::string(copy::get_copy(copy::CopyId::tab_home, copy::Language::en));
  const auto open_and_return = [&home](std::string_view word) {
    if (!tap_sim_text(word)) return false;
    advance_sim_app(100);
    expect_text("Set 2 of 3");
    if (!tap_sim_text(home)) return false;
    advance_sim_app(100);
    expect_text("Back to session");
    expect_text("Routine B · B1");
    return true;
  };
  if (!open_and_return("Routine B · B1")) return;
  if (!open_and_return("Back to session")) return;
  // Every tab has the pill.
  if (!tap_sim_text(copy::get_copy(copy::CopyId::tab_stats, copy::Language::en))) return;
  advance_sim_app(100);
  if (!open_and_return("Routine B · B1")) return;
  // The session ends 2 h after its last set: no tap, the pill goes and the card says NEXT.
  advance_sim_app(108 * kMinuteMs);
  lv_obj_update_layout(lv_screen_active());
  expect_no_text("Routine B · B1");
  expect_text("Next");
  expect_text("Other routine");
  int32_t opened = 0;
  for (const std::string& line : get_sim_app_log()) opened += line == "app: open session B B1" ? 1 : 0;
  expect(opened == 3, "the pill and the button asked for the session " + std::to_string(opened) + " times, not 3");
  // The shot: the running state again.
  start_sim_app({.running_minutes_ago = 12});
}

void open_reminder() {
  start_sim_app({.last_session_days_ago = 2});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home reminder layout");
  expect_text("Heads-up");
  expect_text("Train by tomorrow");
}

void open_empty() {
  start_sim_app({.history = AppStart::History::none});
  lv_obj_update_layout(lv_screen_active());
  check_tab_layout("home empty layout");
  expect_text("None yet");
  expect_text("Routine A");
  expect_text("A1");
  expect_text("Next in rotation");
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
  start_sim_app({.is_journal_full = true});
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
  expect(!lv_obj_has_flag(find_action(), LV_OBJ_FLAG_CLICKABLE), "the action takes a tap without a journal");
}

void open_other_routine() {
  start_sim_app({});
  if (!tap_sim_text("Other routine")) return;
  advance_sim_app(100);
  expect_text("Routine A");
  expect_text("Routine B");
  if (!tap_sim_text(ui_kit::kIconClose)) return;
  advance_sim_app(100);
  expect_no_text("Routine A");
  if (!tap_sim_text("Other routine")) return;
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
  if (!tap_sim_text("Other routine")) return;  // the shot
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
    // The widest figures too: a two-digit count of days since.
    history::HomeSummary summary = history::make_home_summary(state, {now_ms, false});
    summary.days_since_last = 28;
    // With the suggestion's whole card under it, so a warning too tall pushes the buttons out.
    const history::ui::HomeView view =
        app::ui::make_home_view(summary, suggestion::suggest_next(state, now_ms), due, status, state);
    lv_obj_t* content = app_shell::make_frame({.clock_text = "09:41"});
    history::ui::fill_home(content, view);
    lv_obj_t* old = lv_screen_active();
    lv_screen_load(lv_obj_get_screen(content));
    lv_obj_delete(old);
    lv_obj_update_layout(lv_screen_active());
    check_tab_layout(view.notice->text.c_str());
    // Two lines of warning at most: a third one takes the card's room, and its words go under the buttons.
    const lv_area_t readouts = get_area(get_readouts());
    const int32_t height = readouts.y2 - readouts.y1 + 1;
    if (height > 64) {
      set_sim_scenario_failed("home: '" + view.notice->text + "' makes the readouts " + std::to_string(height) +
                              " px tall, not 64");
    }
    if (!has_sim_failure()) check_text_layout(view.notice->text);
    if (!has_sim_failure()) check_layout_system(view.notice->text);
    if (has_sim_failure()) return;
  }
}

}  // namespace

void add_sim_scenarios_home(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "home", open_home);
  add_sim_scenario(scenarios, "home.running", open_running);
  add_sim_scenario(scenarios, "home.reminder", open_reminder);
  add_sim_scenario(scenarios, "home.empty", open_empty);
  add_sim_scenario(scenarios, "home.no_clock", open_no_clock);
  add_sim_scenario(scenarios, "home.journal_full", open_journal_full);
  add_sim_scenario(scenarios, "home.journal_unavailable", open_journal_unavailable);
  add_sim_scenario(scenarios, "home.other_routine", open_other_routine);
  add_sim_scenario(scenarios, "home.notices", open_notices);
}

}  // namespace sim
