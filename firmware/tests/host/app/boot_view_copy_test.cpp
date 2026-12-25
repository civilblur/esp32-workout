#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "app/model/boot_sequence.h"
#include "app/ui/boot_view_copy.h"

using app::BootState;
using app::ui::BootFacts;
using app::ui::BootReading;
using ui_kit::BootLook;
using ui_kit::BootTone;
using ui_kit::BootView;

namespace {

BootState apply(BootState state, const app::BootEvent& event, int64_t now_ms) {
  return app::next_boot_state(state, event, now_ms);
}

// Loaded (1284 records), a saved network joining.
BootState joining() {
  BootState state = app::make_boot_state(false, 0);
  state = apply(state, app::BootTrainingLoaded{1284}, 10);
  state = apply(state, app::BootNetworkStarted{true}, 20);
  return apply(state, app::BootLinkJoining{}, 30);
}

// Connected and the clock set.
BootState resolved() {
  BootState state = apply(joining(), app::BootClockKnown{}, 40);
  return apply(state, app::BootLinkConnected{}, 50);
}

BootFacts facts_with(std::optional<int32_t> days, int32_t week = 1) {
  return BootFacts{.clock_text = "07:42",
                   .network_name = "Home 2.4G",
                   .crashes_in_a_row = 0,
                   .reading = BootReading{.days_since_last = days, .this_week_count = week, .weekly_target = 2,
                                          .remind_after_days = 3}};
}

std::vector<std::string> names(const BootView& view) {
  std::vector<std::string> found;
  for (const ui_kit::BootLine& line : view.lines) found.push_back(line.name);
  return found;
}

const ui_kit::BootLine& line_named(const BootView& view, const std::string& name) {
  for (const ui_kit::BootLine& line : view.lines) {
    if (line.name == name) return line;
  }
  FAIL("no line " << name);
  return view.lines.front();
}

}  // namespace

TEST_CASE("the screen coming up: DISPLAY and TOUCH OK, the training log pending, the number unknown") {
  const BootView view = app::ui::make_boot_view(app::make_boot_state(false, 0), {});
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log"});
  CHECK(view.lines[0].status == "OK");
  CHECK(view.lines[0].look == BootLook::done);
  CHECK(view.lines[2].status.empty());
  CHECK(view.lines[2].look == BootLook::pending);
  CHECK(view.tone == BootTone::clear);
  CHECK(view.is_scanning);
  CHECK(view.clock == "--:--");
  CHECK_FALSE(view.is_clock_known);
  CHECK(view.ring_tag == "係数");
  CHECK(view.ring_label == "Coefficient");
  CHECK(view.hero == "--");
  CHECK_FALSE(view.is_lit);
  CHECK(view.hue_tag == "色相");
  CHECK(view.hue == "Scanning");
  CHECK(view.verdict_tag == "心理診断");
  CHECK(view.verdict_label == "Psychological scan");
  CHECK(view.verdict == "Scanning");
  CHECK(view.detail == "Waiting for the network");
  CHECK_FALSE(view.is_detail_label);
  REQUIRE(view.readouts.size() == 2);
  CHECK(view.readouts[0].label == "Last session");
  CHECK(view.readouts[0].value == "--");
  CHECK_FALSE(view.readouts[0].is_known);
  CHECK(view.readouts[1].label == "This week");
  CHECK(view.readouts[1].value == "--");
  CHECK(view.safe_title.empty());
}

TEST_CASE("joining: the record count, NETWORK JOINING pending, then the network's name as given on its own row") {
  BootFacts facts;
  facts.network_name = "Home 2.4G";
  const BootView view = app::ui::make_boot_view(joining(), facts);
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log", "Network", ""});
  CHECK(view.lines[2].status == "1284");
  CHECK(view.lines[2].look == BootLook::done);
  CHECK(view.lines[3].status == "Joining");
  CHECK(view.lines[3].look == BootLook::pending);
  CHECK(view.lines[4].status == "Home 2.4G");  // never upper-cased, never in a line's name
  CHECK(view.is_scanning);
}

TEST_CASE("searching: no name row yet, even when a name is known") {
  BootState state = app::make_boot_state(false, 0);
  state = apply(state, app::BootTrainingLoaded{0}, 10);
  state = apply(state, app::BootNetworkStarted{true}, 20);
  const BootView view = app::ui::make_boot_view(state, {.network_name = "Hemma"});
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log", "Network"});
  CHECK(view.lines[3].status == "Searching");
  CHECK(view.lines[2].status == "0");
}

TEST_CASE("connected, the clock pending: CLOCK with the caret, the number still unknown") {
  const BootState state = apply(joining(), app::BootLinkConnected{}, 50);
  const BootView view = app::ui::make_boot_view(state, {.network_name = "Hemma"});
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log", "Network", "", "Clock"});
  CHECK(line_named(view, "Network").status == "Connected");
  CHECK(line_named(view, "Network").look == BootLook::done);
  CHECK(line_named(view, "Clock").look == BootLook::pending);
  CHECK(view.hero == "--");
  CHECK(view.is_scanning);
}

TEST_CASE("clear: 2 of 3 days is 67, NOT A TARGET, TRIGGER LOCKED, the readouts known") {
  const BootView view = app::ui::make_boot_view(resolved(), facts_with(2));
  CHECK(view.tone == BootTone::clear);
  CHECK_FALSE(view.is_scanning);
  CHECK(view.clock == "07:42");
  CHECK(view.is_clock_known);
  CHECK(line_named(view, "Clock").status == "07:42");
  CHECK(line_named(view, "Clock").look == BootLook::done);
  CHECK(view.hero == "67");
  CHECK(view.is_lit);
  CHECK(view.hue == "Clear");
  CHECK(view.verdict_tag == "判定");
  CHECK(view.verdict_label == "Verdict");
  CHECK(view.verdict == "Not a target");
  CHECK(view.detail == "Trigger locked");
  CHECK(view.is_detail_label);
  CHECK(view.readouts[0].value == "2");
  CHECK(view.readouts[0].unit == "days ago");
  CHECK(view.readouts[0].is_known);
  CHECK(view.readouts[1].value == "1");
  CHECK(view.readouts[1].unit == "/ 2");
}

TEST_CASE("clouded: 7 days is 233, ENFORCEMENT MODE: TRAINING, 7 days without training, amber") {
  const BootView view = app::ui::make_boot_view(resolved(), facts_with(7, 0));
  CHECK(view.tone == BootTone::clouded);
  CHECK(view.hero == "233");
  CHECK(view.hue == "Clouded");
  CHECK(view.verdict_tag == "執行モード");
  CHECK(view.verdict_label == "Enforcement mode");
  CHECK(view.verdict == "Training");
  CHECK(view.detail == "7 days without training");
  CHECK_FALSE(view.is_detail_label);
  CHECK(view.readouts[0].value == "7");
  CHECK(view.readouts[1].value == "0");
}

TEST_CASE("clouding: the reminder day itself is 100, amber, the same verdict") {
  const BootView view = app::ui::make_boot_view(resolved(), facts_with(3));
  CHECK(view.tone == BootTone::clouded);
  CHECK(view.hero == "100");
  CHECK(view.hue == "Clouding");
  CHECK(view.verdict == "Training");
  CHECK(view.detail == "3 days without training");
}

TEST_CASE("the last session's words: one day, today, none yet") {
  CHECK(app::ui::make_boot_view(resolved(), facts_with(1)).readouts[0].unit == "day ago");
  const BootView today = app::ui::make_boot_view(resolved(), facts_with(0));
  CHECK(today.readouts[0].value == "TODAY");
  CHECK(today.readouts[0].unit.empty());
  const BootView none = app::ui::make_boot_view(resolved(), facts_with(std::nullopt));
  CHECK(none.readouts[0].value == "NONE YET");
  CHECK(none.hero == "0");  // no session yet: clear
  CHECK(none.verdict == "Not a target");
}

TEST_CASE("CAN'T JOIN: warn, the name kept, CLOCK SKIPPED, the reticle locked without a number") {
  BootState state = apply(joining(), app::BootTick{}, 30 + app::kBootJoinMs);
  const BootView view = app::ui::make_boot_view(state, {.network_name = "Hemma"});
  CHECK(line_named(view, "Network").status == "Can't join");
  CHECK(line_named(view, "Network").look == BootLook::warn);
  CHECK(view.lines[4].status == "Hemma");
  CHECK(line_named(view, "Clock").status == "Skipped");
  CHECK(line_named(view, "Clock").look == BootLook::skipped);
  CHECK_FALSE(view.is_scanning);
  CHECK(view.hero == "--");
  CHECK_FALSE(view.is_lit);
  // No verdict without the clock: no hue word, no SCANNING, only the detail.
  CHECK(view.hue.empty());
  CHECK(view.hue_tag.empty());
  CHECK(view.verdict.empty());
  CHECK(view.verdict_tag.empty());
  CHECK(view.verdict_label.empty());
  CHECK(view.detail == "Can't join the network");
}

TEST_CASE("the clock skipped after CONNECTED: no verdict, no hue word, no detail") {
  BootState state = apply(joining(), app::BootLinkConnected{}, 50);
  state = apply(state, app::BootTick{}, 50 + app::kBootClockMs);
  const BootView view = app::ui::make_boot_view(state, {});
  CHECK(view.hue.empty());
  CHECK(view.verdict.empty());
  CHECK(view.detail.empty());
}

TEST_CASE("one day without training is singular (the reminder after 1 day)") {
  BootFacts facts = facts_with(1);
  facts.reading->remind_after_days = 1;
  const BootView view = app::ui::make_boot_view(resolved(), facts);
  CHECK(view.hero == "100");
  CHECK(view.detail == "1 day without training");
}

TEST_CASE("NOT SET UP: warn, no name row, no CLOCK line, the Wi-Fi list next") {
  BootState state = app::make_boot_state(false, 0);
  state = apply(state, app::BootTrainingLoaded{4}, 10);
  state = apply(state, app::BootNetworkStarted{false}, 20);
  const BootView view = app::ui::make_boot_view(state, {});
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log", "Network"});
  CHECK(view.lines[3].status == "Not set up");
  CHECK(view.lines[3].look == BootLook::warn);
  CHECK(view.detail == "Choose your network");
}

TEST_CASE("the safe start: red-magenta, the restarts in a row, the rest skipped, START AGAIN") {
  const BootView view = app::ui::make_boot_view(app::make_boot_state(true, 0), {.crashes_in_a_row = 3});
  CHECK(view.tone == BootTone::safe);
  CHECK_FALSE(view.is_scanning);
  CHECK(names(view) == std::vector<std::string>{"Display", "Touch", "Training log", "Network", "Clock"});
  CHECK(view.lines[1].status == "OK");
  for (size_t index = 2; index < view.lines.size(); ++index) {
    CHECK(view.lines[index].status == "Skipped");
    CHECK(view.lines[index].look == BootLook::skipped);
  }
  CHECK(view.ring_tag == "再起動");
  CHECK(view.ring_label == "Restarts");
  CHECK(view.hero == "3");
  CHECK(view.is_lit);
  CHECK(view.hue_tag.empty());
  CHECK(view.hue == "In a row");
  CHECK(view.readouts.empty());
  CHECK(view.note == "Your settings are saved.");
  CHECK(view.verdict.empty());
  CHECK(view.safe_title == "Safe start");
  CHECK(view.safe_detail == "Started with display and touch only");
  CHECK(view.retry == "Start again");
  CHECK(view.clock == "--:--");
}

// A journal that can't be read has no record count: "0" would read as an empty log.
TEST_CASE("an unreadable training log says so instead of a count") {
  BootState state = app::make_boot_state(false, 0);
  state = apply(state, app::BootTrainingLoaded{.record_count = 0, .is_unreadable = true}, 10);
  const BootView view = app::ui::make_boot_view(state, {});
  // On its own row, as the network's name: the words don't fit beside TRAINING LOG.
  REQUIRE(view.lines.size() == 4);
  CHECK(view.lines[2].name == "Training log");
  CHECK(view.lines[2].status.empty());
  CHECK(view.lines[3].name.empty());
  CHECK(view.lines[3].status == "Can't read");
  CHECK(view.lines[3].look == BootLook::warn);
}

// The seeds alone (or half a replay) would read as "no session yet, not a target".
TEST_CASE("an unreadable log gives no verdict, no coefficient and no readouts, the clock set or not") {
  BootState state = app::make_boot_state(false, 0);
  state = apply(state, app::BootTrainingLoaded{.is_unreadable = true}, 10);
  state = apply(state, app::BootNetworkStarted{true}, 20);
  state = apply(state, app::BootLinkJoining{}, 30);
  const BootState set = apply(apply(state, app::BootClockKnown{}, 40), app::BootLinkConnected{}, 50);
  for (const BootState& at : {state, set}) {
    // Even handed a reading, the view shows none of it.
    const BootView view = app::ui::make_boot_view(at, facts_with(std::nullopt, 0));
    CHECK(view.hero == "--");
    CHECK_FALSE(view.is_lit);
    CHECK(view.hue.empty());
    CHECK(view.hue_tag.empty());
    CHECK(view.verdict_label.empty());
    CHECK(view.verdict.empty());
    CHECK(view.detail.empty());
    REQUIRE(view.readouts.size() == 2);
    for (const ui_kit::BootReadout& readout : view.readouts) {
      CHECK(readout.value == "--");
      CHECK_FALSE(readout.is_known);
    }
  }
}
