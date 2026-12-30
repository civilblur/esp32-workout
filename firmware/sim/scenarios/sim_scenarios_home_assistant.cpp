// Settings → Home Assistant (home_assistant/ui/ha_page.h) in the real app, talking to demo::DemoHomeAssistant
// (http://192.168.1.20:8123, anna / workout, code 417209). HomeAssistant.dc.html's states:
//   ha.row              CONNECTIONS: Wi-Fi, Home Assistant (the host, 192.168.1.20), Server
//   ha.row_unreachable  the row says Unreachable, in warn
//   ha.form             logged out: the empty form, LOG IN off
//   ha.searching        FIND pressed: Searching… under URL, FIND off
//   ha.not_found        nothing answered: No Home Assistant found. Type its URL
//   ha.found            FIND filled the URL and logged in to nothing (R22)
//   ha.logging_in       LOG IN pressed: Logging in…, the fields take no tap, the password already cleared
//   ha.error            a wrong password: the line under PASSWORD, both credential fields in warn
//   ha.url_error        a URL nothing answers at: the line under URL, its field in warn
//   ha.two_factor       Home Assistant asks for a code: three digits typed
//   ha.wrong_code       a wrong code, in warn
//   ha.two_factor_back  ‹ on the code step: the form again, the login dropped
//   ha.logged_in        logged in from the form: URL, USER NAME, STATUS Connected; no password stored or logged
//   ha.unreachable      a session Home Assistant doesn't answer for: Unreachable, in warn
//   ha.log_out          LOG OUT asks, with what stops
//   ha.logged_out       the confirm's LOG OUT: revoked, erased, the form, the row Not logged in
//   ha.stats_refused    a user who is not an administrator: Home Assistant refused the stats sensors (401), the page
//                       says so under STATUS in warn (`notadmin`)
//   ha.stats_refused_live  the page open, the stats posted (an administrator then); the user loses the right and a set
//                       is logged: the refusal shows on the open page
//   ha.no_reminder_notify (checks, no new look) the heads-up's day with a notify action picked: nothing goes to the
//                       notify action (owner 2026-12-28: the board's reminder takeover instead), not after a restart
//                       either; the stats sensors posted on connect
#include <string>
#include <vector>

#include "app/find_label.h"
#include "demo/demo_home_assistant.h"
#include "history/service/training_store.h"
#include "home_assistant/model/ha_settings_record.h"
#include "home_assistant/service/ha_service.h"
#include "journal/model/record.h"
#include "local_time/model/stockholm_time.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_layout_check.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "sim_text_check.h"
#include "sim_walk_steps.h"
#include "ui_kit/widgets.h"

namespace sim {
namespace {

constexpr int64_t kAnswerMs = 2'000;  // every demo reply is in by then

void expect(bool is_ok, const std::string& what) {
  if (!is_ok) set_sim_scenario_failed("home assistant: " + what);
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

lv_obj_t* get_child(lv_obj_t* obj, int32_t index) { return lv_obj_get_child(obj, index); }

void check_page(const char* what) {
  lv_obj_update_layout(lv_screen_active());
  if (!has_sim_failure()) check_text_layout(what);
  if (!has_sim_failure()) check_layout_system(what);
  if (!has_sim_failure()) check_page_layout(what);
}

// Settings scrolled to its end: CONNECTIONS shows.
void open_settings(const AppStart& start) {
  start_sim_app(start);
  tap("SETTINGS");
  lv_obj_t* list = get_child(get_child(lv_screen_active(), 1), 0);
  lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
  settle();
}

void open_ha(const AppStart& start) {
  open_settings(start);
  tap("Home Assistant");
}

// The form's parts: the column is the screen's third child (status bar, header, column, foot); its first child is
// the note at the top (hidden unless a log-out could not erase the saved login).
enum FormPart : int32_t { kNote = 0, kUrlRow = 2, kUrlLine = 3, kUsername = 5, kPassword = 7, kError = 8 };
lv_obj_t* get_form_part(FormPart part) { return get_child(get_child(lv_screen_active(), 2), part); }
lv_obj_t* get_url_field() { return get_child(get_form_part(kUrlRow), 0); }

std::string get_field_text(lv_obj_t* field) { return lv_textarea_get_text(ui_kit::get_text_field_textarea(field)); }

// A field's typing page, the text typed key by key, DONE.
void type_into(lv_obj_t* field, const std::string& text, bool is_digits = false) {
  lv_obj_send_event(field, LV_EVENT_CLICKED, nullptr);
  settle();
  WalkSteps steps("ha.typing", copy::Language::en);
  if (is_digits) steps.tap("123");
  steps.type(text).tap_key("Done");
  if (run_sim_walk(steps.take())) settle();
}

void find_url() {
  tap("Find");
  settle(kAnswerMs);
}

// FIND, then the user name and the password typed.
void fill_form(const std::string& password) {
  find_url();
  type_into(get_form_part(kUsername), std::string(demo::kDemoHaUsername));
  type_into(get_form_part(kPassword), password);
}

void log_in(const std::string& password, int64_t wait_ms = kAnswerMs) {
  fill_form(password);
  tap("Log in");
  settle(wait_ms);
}

bool has_password_anywhere(std::string_view password) {
  for (const std::string& line : get_sim_app_log()) {
    if (line.find(password) != std::string::npos) return true;
  }
  return false;
}

// The confirm's action: the label with these words in the screen's last child, over the page's own button.
void tap_confirm_action(std::string_view words) {
  std::vector<lv_obj_t*> open{get_child(lv_screen_active(), -1)};
  while (!open.empty()) {
    lv_obj_t* at = open.back();
    open.pop_back();
    if (lv_obj_check_type(at, &lv_label_class) && std::string_view(lv_label_get_text(at)) == words) {
      while (!lv_obj_has_flag(at, LV_OBJ_FLAG_CLICKABLE)) at = lv_obj_get_parent(at);
      lv_obj_send_event(at, LV_EVENT_CLICKED, nullptr);
      return;
    }
    for (uint32_t index = 0; index < lv_obj_get_child_count(at); ++index) {
      open.push_back(get_child(at, static_cast<int32_t>(index)));
    }
  }
  expect(false, "no '" + std::string(words) + "' in the confirm");
}

// The pad's key: the foot (the screen's last child) holds the pad, rows of 3, the last one VERIFY, 0, delete.
lv_obj_t* get_pad_key(char digit) {
  lv_obj_t* pad = get_child(get_child(lv_screen_active(), -1), 0);
  const int32_t at = digit == '0' ? 10 : digit - '1';
  return get_child(get_child(pad, at / 3), at % 3);
}

void type_code(std::string_view digits) {
  for (const char digit : digits) lv_obj_send_event(get_pad_key(digit), LV_EVENT_CLICKED, nullptr);
  settle();
}

// The header's back: the first child of the screen's second.
void tap_back() {
  lv_obj_send_event(get_child(get_child(lv_screen_active(), 1), 0), LV_EVENT_CLICKED, nullptr);
  settle();
}

void open_row() {
  open_settings({.ha = {.is_logged_in = true}});
  expect_text("Home Assistant");
  expect_text("192.168.1.20");
  check_page("ha row");
}

void open_row_unreachable() {
  open_settings({.ha = {.is_logged_in = true, .is_reachable = false}});
  expect_text("Unreachable");
  check_page("ha row unreachable");
}

void open_form() {
  open_ha({});
  expect_text("URL");
  expect_text("User name");
  expect_text("Password");
  expect_text("Find");
  expect_text("Log in");
  expect(lv_obj_has_flag(get_form_part(kNote), LV_OBJ_FLAG_HIDDEN), "the top note shows on a plain form");
  expect(!lv_obj_has_flag(get_form_part(kUrlRow), LV_OBJ_FLAG_HIDDEN), "no URL row");
  expect(lv_obj_get_child_count(get_form_part(kUrlRow)) == 2, "the URL row is not the field and FIND");
  expect(find_sim_tap_target("Log in") == nullptr, "LOG IN takes a tap on an empty form");
  check_page("ha form");
}

void open_searching() {
  open_ha({});
  tap("Find");
  settle(100);
  expect_text("Searching…");
  expect(find_sim_tap_target("Find") == nullptr, "FIND takes a tap while it searches");
  check_page("ha searching");
}

void open_not_found() {
  open_ha({.ha = {.is_discoverable = false}});
  find_url();
  expect_text("No Home Assistant found. Type its URL");
  expect(get_field_text(get_url_field()).empty(), "the URL field was filled");
  check_page("ha not found");
}

void open_found() {
  open_ha({});
  find_url();
  expect(get_field_text(get_url_field()) == demo::kDemoHaUrl, "FIND did not fill the URL");
  expect(get_sim_home_assistant()->get_request_lines().empty(), "FIND sent a request (it must never log in)");
  expect_no_text("Searching…");
  check_page("ha found");
}

void open_logging_in() {
  open_ha({});
  log_in(std::string(demo::kDemoHaPassword), 100);
  expect_text("Logging in…");
  expect(lv_obj_has_state(get_form_part(kUsername), LV_STATE_DISABLED), "the user name takes a tap while logging in");
  expect(find_sim_tap_target("Find") == nullptr, "FIND takes a tap while logging in");
  check_page("ha logging in");
}

void open_error() {
  open_ha({});
  log_in("wrong");
  expect_text("Wrong user name or password");
  expect(get_field_text(get_form_part(kPassword)).empty(), "the password stays after LOG IN");
  expect(!lv_obj_has_flag(get_form_part(kError), LV_OBJ_FLAG_HIDDEN), "no line under PASSWORD");
  expect(find_sim_tap_target("Log in") == nullptr, "LOG IN takes a tap without a password");
  expect(!has_password_anywhere("wrong"), "the password reached a log line");
  check_page("ha error");
}

void open_url_error() {
  open_ha({});
  type_into(get_url_field(), "192.168.1.99", true);
  type_into(get_form_part(kUsername), std::string(demo::kDemoHaUsername));
  type_into(get_form_part(kPassword), std::string(demo::kDemoHaPassword));
  tap("Log in");
  settle(kAnswerMs);
  expect_text("Can't reach Home Assistant");
  expect(get_field_text(get_url_field()) == "192.168.1.99", "the URL as typed is gone");
  check_page("ha url error");
}

void open_two_factor_step() {
  open_ha({.ha = {.asks_two_factor = true}});
  log_in(std::string(demo::kDemoHaPassword));
  expect_text("Two-factor code");
  expect_text("From your authenticator app");
  expect_text("Verify");
}

void open_two_factor() {
  open_two_factor_step();
  type_code("417");
  expect_text("417");
  check_page("ha two factor");
}

void open_wrong_code() {
  open_two_factor_step();
  type_code("123456");
  tap("Verify");
  settle(kAnswerMs);
  expect_text("Wrong code");
  expect_no_text("From your authenticator app");
  check_page("ha wrong code");
}

void open_two_factor_back() {
  open_two_factor_step();
  type_code("417");
  tap_back();
  expect_text("Find");
  expect_no_text("Two-factor code");
  check_page("ha two factor back");
}

void open_logged_in() {
  open_ha({});
  log_in(std::string(demo::kDemoHaPassword));
  expect_text("http://192.168.1.20:8123");
  expect_text("anna");
  expect_text("Connected");
  expect_text("Log out");
  expect(get_sim_ha_service()->has_session(), "no session");
  expect(!has_password_anywhere(demo::kDemoHaPassword), "the password reached a log line");
  check_page("ha logged in");
}

void open_unreachable() {
  open_ha({.ha = {.is_logged_in = true, .is_reachable = false}});
  expect_text("Unreachable");
  check_page("ha unreachable");
}

void open_log_out() {
  open_ha({.ha = {.is_logged_in = true}});
  expect_text("Connected");
  tap("Log out");
  expect_text("Log out of Home Assistant?");
  expect_text("Music, trigger buttons and relative brightness stop until you log in again. Your choices are kept.");
  check_text_layout("ha log out");
}

void open_logged_out() {
  open_log_out();
  tap_confirm_action("LOG OUT");
  settle(kAnswerMs);
  expect_text("Find");
  expect(!get_sim_ha_service()->has_session(), "the session is still there");
  const std::vector<std::string>& lines = get_sim_home_assistant()->get_request_lines();
  expect(!lines.empty() && lines.back() == "POST /auth/revoke", "the refresh token was not revoked");
  tap_back();
  expect_text("Not logged in");
  check_page("ha logged out");
}

constexpr std::string_view kNotAdmin = "Stats in Home Assistant need an administrator user";

void open_stats_refused() {
  open_ha({.ha = {.is_logged_in = true, .is_admin = false}});
  settle(kAnswerMs);
  expect_text("Connected");
  expect_text(kNotAdmin);
  expect(get_sim_home_assistant()->get_posted_states().empty(), "a state was kept for a user who is not an admin");
  check_page("ha stats refused");
}

void open_stats_refused_live() {
  open_ha({.ha = {.is_logged_in = true}});
  settle(kAnswerMs);
  expect_text("Connected");
  expect_no_text(kNotAdmin);
  demo::DemoHomeAssistant& ha = *get_sim_home_assistant();
  expect(ha.get_posted_states().contains("sensor.workout_week"), "the week sensor was not posted on connect");
  ha.is_admin = false;
  // A set logged: THIS WEEK says another count, so the week sensor goes again and is refused.
  history::TrainingStore& training = *get_sim_training();
  const auto& routine = training.get_state().routines.front();
  // 09:45 on the sim's Thursday: a new training day this week.
  const int64_t now_ms = local_time::from_stockholm({2026, 12, 24}, 9 * 60 + 45, 0, 0) * 1000;
  training.log_set({.routine_id = routine.id,
                    .variant_index = 0,
                    .exercise_id = routine.entries.front().exercise_id,
                    .weight_g = 60000,
                    .reps = 8},
                   {now_ms, false}, [](auto) {});
  settle(kAnswerMs);
  expect_text(kNotAdmin);
  check_page("ha stats refused live");
}

journal::Record make_notify_settings() {
  home_assistant::HaSettings settings;
  settings.notify_action = "notify.mobile_app_phone";
  journal::Record record;
  record.id = *journal::RecordId::parse_hex(home_assistant::kHaSettingsId);
  record.kind = journal::RecordKind::ha_settings;
  record.changed_at_ms = 1;
  record.data = home_assistant::encode_ha_settings(settings);
  return record;
}

void open_no_reminder_notify() {
  const AppStart start{.last_session_days_ago = 2,  // the heads-up's day
                       .extra_records = {make_notify_settings()},
                       .ha = {.is_logged_in = true},
                       .has_reminder_takeover = true};
  start_sim_app(start);
  settle(kAnswerMs);
  expect(get_sim_home_assistant()->get_notifications().empty(), "the heads-up went to the notify action");
  expect(is_shown("DISMISS"), "the heads-up's takeover is not up");
  const auto& states = get_sim_home_assistant()->get_posted_states();
  expect(states.contains("sensor.workout_last_session") && states.contains("sensor.workout_week"),
         "the stats sensors were not posted on connect");
  AppStart again = start;
  again.keeps_stores = true;
  start_sim_app(again);  // a restart, the same day
  settle(kAnswerMs);
  expect(get_sim_home_assistant()->get_notifications().empty(), "the heads-up went after the restart");
}

}  // namespace

void add_sim_scenarios_home_assistant(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "ha.row", open_row);
  add_sim_scenario(scenarios, "ha.row_unreachable", open_row_unreachable);
  add_sim_scenario(scenarios, "ha.form", open_form);
  add_sim_scenario(scenarios, "ha.searching", open_searching);
  add_sim_scenario(scenarios, "ha.not_found", open_not_found);
  add_sim_scenario(scenarios, "ha.found", open_found);
  add_sim_scenario(scenarios, "ha.logging_in", open_logging_in);
  add_sim_scenario(scenarios, "ha.error", open_error);
  add_sim_scenario(scenarios, "ha.url_error", open_url_error);
  add_sim_scenario(scenarios, "ha.two_factor", open_two_factor);
  add_sim_scenario(scenarios, "ha.wrong_code", open_wrong_code);
  add_sim_scenario(scenarios, "ha.two_factor_back", open_two_factor_back);
  add_sim_scenario(scenarios, "ha.logged_in", open_logged_in);
  add_sim_scenario(scenarios, "ha.unreachable", open_unreachable);
  add_sim_scenario(scenarios, "ha.log_out", open_log_out);
  add_sim_scenario(scenarios, "ha.logged_out", open_logged_out);
  add_sim_scenario(scenarios, "ha.stats_refused", open_stats_refused);
  add_sim_scenario(scenarios, "ha.stats_refused_live", open_stats_refused_live);
  add_sim_scenario(scenarios, "ha.no_reminder_notify", open_no_reminder_notify);
}

}  // namespace sim
