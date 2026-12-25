#include <doctest/doctest.h>

#include <climits>
#include <optional>

#include "app/model/boot_sequence.h"

using app::BootClock;
using app::BootExit;
using app::BootNetwork;
using app::BootState;

namespace {

constexpr int64_t kShown = 1'000;  // the screen came up 1 s after power-on

BootState apply(BootState state, const app::BootEvent& event, int64_t now_ms) {
  return app::next_boot_state(state, event, now_ms);
}

// Loaded and the network started with a saved network, at kShown + 100.
BootState searching() {
  BootState state = app::make_boot_state(false, kShown);
  state = apply(state, app::BootTrainingLoaded{1284}, kShown + 50);
  return apply(state, app::BootNetworkStarted{true}, kShown + 100);
}

}  // namespace

TEST_CASE("the training coefficient: days since the last session over the reminder's days, x 100, rounded") {
  CHECK(app::get_training_coefficient(2, 3) == 67);
  CHECK(app::get_training_coefficient(7, 3) == 233);
  CHECK(app::get_training_coefficient(3, 3) == 100);
  CHECK(app::get_training_coefficient(1, 3) == 33);
  CHECK(app::get_training_coefficient(0, 3) == 0);
  CHECK(app::get_training_coefficient(1, 8) == 13);  // 12.5: half up
  CHECK(app::get_training_coefficient(5, 2) == 250);
}

TEST_CASE("the training coefficient's edges: no session, the reminder off, a negative or a huge gap") {
  CHECK(app::get_training_coefficient(std::nullopt, 3) == 0);
  CHECK(app::get_training_coefficient(5, 0) == 0);
  CHECK(app::get_training_coefficient(5, -2) == 0);
  CHECK(app::get_training_coefficient(-4, 3) == 0);
  CHECK(app::get_training_coefficient(9, 3) == 300);
  CHECK(app::get_training_coefficient(10, 3) == 300);  // capped
  CHECK(app::get_training_coefficient(100'000, 3) == 300);
  CHECK(app::get_training_coefficient(INT32_MAX, 1) == 300);
  CHECK(app::get_training_coefficient(INT32_MAX, INT32_MAX) == 100);
  CHECK(app::get_training_coefficient(INT32_MIN, 3) == 0);
}

TEST_CASE("the hue: clear under 100, clouding to 199, clouded from 200") {
  CHECK(app::get_training_hue(0) == app::TrainingHue::clear);
  CHECK(app::get_training_hue(99) == app::TrainingHue::clear);
  CHECK(app::get_training_hue(100) == app::TrainingHue::clouding);
  CHECK(app::get_training_hue(199) == app::TrainingHue::clouding);
  CHECK(app::get_training_hue(200) == app::TrainingHue::clouded);
  CHECK(app::get_training_hue(300) == app::TrainingHue::clouded);
}

TEST_CASE("the screen comes up loading the training log, scanning, going nowhere") {
  const BootState state = app::make_boot_state(false, kShown);
  CHECK_FALSE(state.record_count);
  CHECK(state.network == BootNetwork::waiting);
  CHECK(state.clock == BootClock::waiting);
  CHECK(app::is_boot_scanning(state));
  CHECK(app::get_boot_exit(state, kShown + 60'000) == BootExit::none);
  CHECK_FALSE(app::get_boot_deadline(state));
}

TEST_CASE("a saved network: loaded, searching, joining, connected, the clock set, held, then HOME") {
  BootState state = searching();
  CHECK(state.record_count == 1284);
  CHECK(state.network == BootNetwork::searching);
  CHECK(state.clock == BootClock::waiting);
  CHECK(app::get_boot_deadline(state) == kShown + 100 + app::kBootSearchMs);

  state = apply(state, app::BootLinkJoining{}, kShown + 900);
  CHECK(state.network == BootNetwork::joining);
  CHECK(app::get_boot_deadline(state) == kShown + 900 + app::kBootJoinMs);

  state = apply(state, app::BootLinkConnected{}, kShown + 3'000);
  CHECK(state.network == BootNetwork::connected);
  CHECK(state.clock == BootClock::pending);
  CHECK(app::is_boot_scanning(state));
  CHECK(app::get_boot_deadline(state) == kShown + 3'000 + app::kBootClockMs);

  state = apply(state, app::BootClockKnown{}, kShown + 4'000);
  CHECK(state.clock == BootClock::set);
  CHECK_FALSE(app::is_boot_scanning(state));
  const int64_t home_at = kShown + 4'000 + app::kBootResolveMs + app::kBootHoldMs;
  CHECK(app::get_boot_deadline(state) == home_at);
  CHECK(app::get_boot_exit(state, home_at - 1) == BootExit::none);
  CHECK(app::get_boot_exit(state, home_at) == BootExit::home);
}

TEST_CASE("a retry while joining keeps the join's 15 s") {
  BootState state = apply(searching(), app::BootLinkJoining{}, kShown + 500);
  state = apply(state, app::BootLinkJoining{}, kShown + 5'000);
  CHECK(state.network_since_ms == kShown + 500);
  state = apply(state, app::BootTick{}, kShown + 500 + app::kBootJoinMs);
  CHECK(state.network == BootNetwork::cant_join);
}

TEST_CASE("the clock known before the network: CLOCK shows the time once NETWORK is connected") {
  BootState state = apply(searching(), app::BootClockKnown{}, kShown + 200);
  CHECK(state.clock == BootClock::waiting);  // the line comes after NETWORK
  CHECK(state.is_clock_known);
  state = apply(state, app::BootLinkConnected{}, kShown + 700);
  CHECK(state.clock == BootClock::set);
  CHECK(state.clock_since_ms == kShown + 700);
}

TEST_CASE("everything at once: never before the minimum time on screen") {
  BootState state = apply(searching(), app::BootClockKnown{}, kShown + 100);
  state = apply(state, app::BootLinkConnected{}, kShown + 100);
  const int64_t resolved_home = kShown + 100 + app::kBootResolveMs + app::kBootHoldMs;
  CHECK(resolved_home >= kShown + app::kBootMinShownMs);
  CHECK(app::get_boot_deadline(state) == resolved_home);
  // The clock skipped right away (connected at once, then 10 s): no verdict, but still one band pass.
  BootState fast = app::make_boot_state(false, kShown);
  fast = apply(fast, app::BootTrainingLoaded{0}, kShown);
  fast = apply(fast, app::BootNetworkStarted{true}, kShown);
  fast = apply(fast, app::BootLinkConnected{}, kShown);
  fast = apply(fast, app::BootTick{}, kShown + app::kBootClockMs);
  CHECK(fast.clock == BootClock::skipped);
  CHECK(app::get_boot_exit(fast, kShown + app::kBootClockMs) == BootExit::home);
}

TEST_CASE("no answer while searching: CAN'T JOIN after 10 s, CLOCK SKIPPED, HOME 1 s later") {
  BootState state = apply(searching(), app::BootTick{}, kShown + 100 + app::kBootSearchMs - 1);
  CHECK(state.network == BootNetwork::searching);
  const int64_t failed_at = kShown + 100 + app::kBootSearchMs;
  state = apply(state, app::BootTick{}, failed_at);
  CHECK(state.network == BootNetwork::cant_join);
  CHECK(state.clock == BootClock::skipped);
  CHECK_FALSE(app::is_boot_scanning(state));
  CHECK(app::get_boot_deadline(state) == failed_at + app::kBootCantJoinMs);
  CHECK(app::get_boot_exit(state, failed_at + app::kBootCantJoinMs - 1) == BootExit::none);
  CHECK(app::get_boot_exit(state, failed_at + app::kBootCantJoinMs) == BootExit::home);  // the saved network's rule
}

TEST_CASE("CAN'T JOIN with the clock known: the verdict still resolves, then HOME") {
  BootState state = apply(searching(), app::BootClockKnown{}, kShown + 150);
  state = apply(state, app::BootLinkJoining{}, kShown + 200);
  const int64_t failed_at = kShown + 200 + app::kBootJoinMs;
  state = apply(state, app::BootTick{}, failed_at);
  CHECK(state.network == BootNetwork::cant_join);
  CHECK(state.clock == BootClock::set);
  CHECK(app::get_boot_deadline(state) == failed_at + app::kBootResolveMs + app::kBootHoldMs);
}

TEST_CASE("a link that comes up during CAN'T JOIN changes nothing") {
  BootState state = apply(searching(), app::BootTick{}, kShown + 100 + app::kBootSearchMs);
  const BootState after = apply(state, app::BootLinkConnected{}, kShown + 100 + app::kBootSearchMs + 200);
  CHECK(after.network == BootNetwork::cant_join);
  CHECK(after.clock == BootClock::skipped);
}

TEST_CASE("a timeout applies with the next event too, not only a tick") {
  BootState state = apply(searching(), app::BootLinkJoining{}, kShown + 100 + app::kBootSearchMs + 5);
  CHECK(state.network == BootNetwork::cant_join);
}

TEST_CASE("no saved network: NOT SET UP, held 1 s (and one band pass), then the Wi-Fi setup pages") {
  BootState state = app::make_boot_state(false, kShown);
  state = apply(state, app::BootTrainingLoaded{3}, kShown + 50);
  state = apply(state, app::BootNetworkStarted{false}, kShown + 100);
  CHECK(state.network == BootNetwork::not_set_up);
  CHECK(state.clock == BootClock::waiting);
  CHECK(app::get_boot_deadline(state) == kShown + app::kBootMinShownMs);
  CHECK(app::get_boot_exit(state, kShown + app::kBootMinShownMs - 1) == BootExit::none);
  CHECK(app::get_boot_exit(state, kShown + app::kBootMinShownMs) == BootExit::setup);
  // A late start: 1 s after NOT SET UP.
  BootState late = apply(app::make_boot_state(false, kShown), app::BootNetworkStarted{false}, kShown + 5'000);
  CHECK(app::get_boot_deadline(late) == kShown + 5'000 + app::kBootCantJoinMs);
}

TEST_CASE("the clock pending 10 s after CONNECTED: SKIPPED, no verdict, HOME") {
  BootState state = apply(searching(), app::BootLinkConnected{}, kShown + 500);
  state = apply(state, app::BootTick{}, kShown + 500 + app::kBootClockMs);
  CHECK(state.clock == BootClock::skipped);
  CHECK(app::get_boot_exit(state, kShown + 500 + app::kBootClockMs) == BootExit::home);
  // The clock known after that changes nothing.
  CHECK(apply(state, app::BootClockKnown{}, kShown + 500 + app::kBootClockMs + 1).clock == BootClock::skipped);
}

TEST_CASE("the safe start: DISPLAY and TOUCH only, the rest skipped, nothing moves, no exit") {
  BootState state = app::make_boot_state(true, kShown);
  CHECK(state.network == BootNetwork::skipped);
  CHECK(state.clock == BootClock::skipped);
  CHECK_FALSE(app::is_boot_scanning(state));
  state = apply(state, app::BootTrainingLoaded{12}, kShown + 50);
  state = apply(state, app::BootNetworkStarted{true}, kShown + 60);
  state = apply(state, app::BootLinkConnected{}, kShown + 70);
  CHECK(state.network == BootNetwork::skipped);
  CHECK_FALSE(state.record_count);
  CHECK(app::get_boot_exit(state, kShown + 3'600'000) == BootExit::none);
  CHECK_FALSE(app::get_boot_deadline(state));
}

TEST_CASE("a second network start changes nothing") {
  BootState state = apply(searching(), app::BootLinkJoining{}, kShown + 300);
  CHECK(apply(state, app::BootNetworkStarted{false}, kShown + 400).network == BootNetwork::joining);
}

// No reading to resolve or to hold: the screen leaves as with CLOCK SKIPPED.
TEST_CASE("an unreadable log: the clock set, no verdict to hold, HOME after one band pass") {
  BootState state = app::make_boot_state(false, kShown);
  state = apply(state, app::BootTrainingLoaded{.is_unreadable = true}, kShown + 50);
  state = apply(state, app::BootNetworkStarted{true}, kShown + 100);
  state = apply(state, app::BootClockKnown{}, kShown + 200);
  state = apply(state, app::BootLinkConnected{}, kShown + 300);
  CHECK(state.clock == BootClock::set);
  CHECK(app::get_boot_exit(state, kShown + app::kBootMinShownMs - 1) == BootExit::none);
  CHECK(app::get_boot_exit(state, kShown + app::kBootMinShownMs) == BootExit::home);
  CHECK(app::get_boot_deadline(state) == kShown + app::kBootMinShownMs);
}
