// The boot screen's states (Boot.dc.html; GLOSSARY "Boot screen"), the real app on the demo sources, each shot while
// the boot screen is still up:
//   boot.scanning     "Hemma" saved, the router down: NETWORK JOINING with the caret, the name "Hemma" as given on its
//                     own row, the number "--", PSYCHOLOGICAL SCAN: SCANNING; the rings and the band move
//   boot.clear        the last session 2 days ago, the reminder after 3: 67, CLEAR, NOT A TARGET, TRIGGER LOCKED,
//                     LAST SESSION 2 DAYS AGO; once resolved nothing moves; HOME follows
//   boot.clouded      6 days ago: 200, CLOUDED (amber), ENFORCEMENT MODE: TRAINING, "6 days without training"
//   boot.cant_join    the router down 15 s: NETWORK CAN'T JOIN (warn), CLOCK SKIPPED, no verdict; then HOME (the
//                     saved network's rule), never the Wi-Fi list
//   boot.log_unreadable  the journal's files fail to mount: TRAINING LOG, "Can't read" under it (warn), no count; the
//                     clock set, yet no verdict: the number and both readouts "--"
//   boot.not_set_up   nothing saved: NETWORK NOT SET UP, "Choose your network"; then the Wi-Fi list
//   boot.safe_start   3 crashes in a row: RESTARTS 3 IN A ROW (red-magenta), the lines after TOUCH SKIPPED, "Your
//                     settings are saved.", SAFE START, START AGAIN; nothing moves
// The lines type in LVGL time, so each runs frames (run_sim_frames) before its checks; the shot follows shortly after.
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/boot_sequence.h"
#include "copy/copy.h"
#include "lvgl.h"
#include "sim_app.h"
#include "sim_display.h"
#include "sim_scenarios.h"
#include "sim_tab_check.h"
#include "ui_kit/text_case.h"
#include "ui_kit/ui/boot_screen.h"

namespace sim {

lv_obj_t* find_keyed(lv_obj_t* obj, std::string_view layout_key);  // sim_scenarios_start_up.cpp

namespace {

using copy::CopyId;

constexpr uint32_t kShotAfterMs = 100;

std::string word(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

void fail(const std::string& reason) { set_sim_scenario_failed("boot: " + reason); }

void expect_shown(const std::string& text) {
  if (!app::find_label_centre(text)) fail("no visible '" + text + "'");
}

void expect_hidden(const std::string& text) {
  if (app::find_label_centre(text)) fail("'" + text + "' shows");
}

bool is_boot_up() { return find_keyed(lv_screen_active(), "boot_heading") != nullptr; }

void expect_moving(bool is_moving) {
  if (!is_boot_up()) return fail("the boot screen is gone");
  if (ui_kit::is_boot_screen_moving(lv_screen_active()) != is_moving) {
    fail(is_moving ? "nothing moves while it scans" : "something still moves once it is resolved");
  }
}

// The shown lines up to now: DISPLAY and TOUCH OK and the TRAINING LOG's count are on every normal start.
void expect_first_lines() {
  for (const CopyId id : {CopyId::boot_display, CopyId::boot_touch, CopyId::boot_training_log, CopyId::boot_ok}) {
    expect_shown(word(id));
  }
}

void open_scanning() {
  start_sim_app({.has_wifi = false, .settle_ms = 0});
  run_sim_frames(1'800);
  expect_first_lines();
  expect_shown(word(CopyId::boot_joining));
  expect_shown("Hemma");  // the network's name as given
  expect_hidden("HEMMA");
  expect_shown("--");
  expect_shown(word(CopyId::boot_scan));
  expect_shown(word(CopyId::boot_waiting_network));
  expect_moving(true);
}

void open_resolved(int32_t days_ago, const std::vector<std::string>& expected) {
  start_sim_app({.last_session_days_ago = days_ago, .settle_ms = 0});
  run_sim_frames(2'000);  // typed, counted up, faded in, locked; HOME comes at 2.4 s
  expect_first_lines();
  expect_shown(word(CopyId::boot_connected));
  expect_shown("Hemma");
  expect_shown("09:41");
  for (const std::string& text : expected) expect_shown(text);
  expect_moving(false);
}

void open_clear() {
  open_resolved(2, {"67", word(CopyId::boot_clear), word(CopyId::boot_verdict), word(CopyId::boot_not_a_target),
                    word(CopyId::boot_trigger_locked), "2 DAYS AGO"});
}

void open_clouded() {
  // The demo moves only its newest session: 6 days is the longest gap it gives (6 of 3 days: 200).
  open_resolved(6, {"200", word(CopyId::boot_clouded), word(CopyId::boot_enforcement), word(CopyId::boot_training),
                    "6 days without training"});
}

// HOME follows a resolved boot screen (the boot.clear path, run on).
void check_home_follows() {
  advance_sim_app(1'000);
  if (is_boot_up()) fail("the boot screen is still up after its hold");
  expect_shown(word(CopyId::tab_home));
}

void open_cant_join() {
  // The join runs (no frames) to 1.5 s before its 15 s, then frames type the lines and pass the timeout.
  start_sim_app({.has_wifi = false, .is_clock_set = false, .settle_ms = app::kBootJoinMs - 1'500});
  run_sim_frames(1'800);
  expect_first_lines();
  expect_shown(word(CopyId::boot_cant_join));
  expect_shown(word(CopyId::boot_skipped));
  expect_shown("Hemma");
  expect_shown(word(CopyId::wifi_cant_join_unnamed));
  expect_hidden(word(CopyId::boot_not_a_target));
  if (!is_boot_up()) fail("the boot screen left before CAN'T JOIN was held");
}

void open_log_unreadable() {
  start_sim_app({.is_journal_unavailable = true, .settle_ms = 0});
  run_sim_frames(1'800);
  expect_first_lines();
  expect_shown(word(CopyId::boot_cant_read));
  expect_shown(word(CopyId::boot_connected));
  expect_shown("09:41");
  expect_shown("--");
  expect_hidden("0");
  for (const CopyId id : {CopyId::boot_scanning, CopyId::boot_clear, CopyId::boot_verdict, CopyId::boot_not_a_target,
                          CopyId::boot_trigger_locked}) {
    expect_hidden(word(id));
  }
  expect_moving(false);
}

void open_not_set_up() {
  start_sim_app({.has_saved_network = false, .settle_ms = 0});
  run_sim_frames(1'500);
  expect_first_lines();
  expect_shown(word(CopyId::boot_not_set_up));
  expect_shown(word(CopyId::wifi_choose));
  expect_hidden(word(CopyId::boot_clock));
}

void open_safe_start() {
  start_sim_app({.is_safe_start = true, .settle_ms = 0});
  run_sim_frames(300);
  for (const CopyId id : {CopyId::boot_display, CopyId::boot_touch, CopyId::boot_skipped, CopyId::boot_restarts,
                          CopyId::boot_in_a_row, CopyId::safe_start_detail, CopyId::boot_safe_start,
                          CopyId::boot_safe_detail, CopyId::safe_start_retry}) {
    expect_shown(word(id));
  }
  expect_shown("3");
  expect_moving(false);
  check_page_layout("boot safe start layout");
}

}  // namespace

void add_sim_scenarios_boot(std::vector<SimScenario>& scenarios) {
  add_sim_scenario(scenarios, "boot.scanning", open_scanning, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.clear", open_clear, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.clear.home", [] {
    open_clear();
    check_home_follows();
  });
  add_sim_scenario(scenarios, "boot.clouded", open_clouded, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.cant_join", open_cant_join, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.log_unreadable", open_log_unreadable, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.not_set_up", open_not_set_up, kShotAfterMs);
  add_sim_scenario(scenarios, "boot.safe_start", open_safe_start, kShotAfterMs);
}

}  // namespace sim
