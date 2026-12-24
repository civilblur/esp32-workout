#include <doctest/doctest.h>

#include <array>

#include "app/model/setup_flow.h"

using app::SetupState;
using app::SetupStep;
using network::JoinResult;

namespace {

SetupState step(SetupStep s, bool is_clock_synced = false) { return SetupState{s, is_clock_synced}; }

}  // namespace

TEST_CASE("a saved network at boot: joining, then done once it connects") {
  SetupState state = app::next_setup_state(SetupState{}, app::BootWithNetwork{});
  CHECK(state.step == SetupStep::joining);
  state = app::next_setup_state(state, app::JoinDone{JoinResult::connected});
  CHECK(state.step == SetupStep::done);
}

TEST_CASE("no network at boot: the list") {
  CHECK(app::next_setup_state(SetupState{}, app::BootWithoutNetwork{}).step == SetupStep::wifi_list);
}

TEST_CASE("a locked network asks for its password, an open one joins") {
  CHECK(app::next_setup_state(step(SetupStep::wifi_list), app::NetworkPicked{true}).step == SetupStep::wifi_password);
  CHECK(app::next_setup_state(step(SetupStep::wifi_list), app::NetworkPicked{false}).step == SetupStep::joining);
}

TEST_CASE("the password entered joins") {
  CHECK(app::next_setup_state(step(SetupStep::wifi_password), app::PasswordEntered{}).step == SetupStep::joining);
}

TEST_CASE("a join that fails, is refused or gets no answer shows the unusable page, and back returns to the list") {
  const std::array<app::SetupEvent, 3> endings{app::JoinDone{JoinResult::wrong_password},
                                               app::JoinDone{JoinResult::failed}, app::JoinTimedOut{}};
  for (const app::SetupEvent& ending : endings) {
    SetupState state = app::next_setup_state(step(SetupStep::joining), ending);
    CHECK(state.step == SetupStep::wifi_unusable);
    CHECK(app::next_setup_state(state, app::Back{}).step == SetupStep::wifi_list);
  }
}

TEST_CASE("the join gives up after 20 s at the latest") { CHECK(app::kJoinTimeoutMs == 20000); }

TEST_CASE("no internet: joined with the clock not synced still goes to done at once") {
  const SetupState state = app::next_setup_state(step(SetupStep::joining, false), app::JoinDone{JoinResult::connected});
  CHECK(state.step == SetupStep::done);
  CHECK_FALSE(state.is_clock_synced);  // the flow never waits for it, never invents it
  CHECK(app::next_setup_state(step(SetupStep::joining, true), app::JoinDone{JoinResult::connected}).is_clock_synced);
}

TEST_CASE("back from the password page returns to the list; elsewhere it changes nothing") {
  CHECK(app::next_setup_state(step(SetupStep::wifi_password), app::Back{}).step == SetupStep::wifi_list);
  CHECK(app::next_setup_state(step(SetupStep::wifi_list), app::Back{}).step == SetupStep::wifi_list);
  CHECK(app::next_setup_state(step(SetupStep::joining), app::Back{}).step == SetupStep::joining);
  CHECK(app::next_setup_state(step(SetupStep::done), app::Back{}).step == SetupStep::done);
}

TEST_CASE("an event a step doesn't take changes nothing (a late answer after the timeout)") {
  CHECK(app::next_setup_state(step(SetupStep::wifi_unusable), app::JoinDone{JoinResult::connected}).step ==
        SetupStep::wifi_unusable);
  CHECK(app::next_setup_state(step(SetupStep::wifi_list), app::JoinTimedOut{}).step == SetupStep::wifi_list);
  CHECK(app::next_setup_state(step(SetupStep::done), app::NetworkPicked{true}).step == SetupStep::done);
  CHECK(app::next_setup_state(step(SetupStep::wifi_password), app::BootWithNetwork{}).step == SetupStep::wifi_password);
}

TEST_CASE("step names for the device log") {
  CHECK(app::to_step_name(SetupStep::wifi_list) == "wifi_list");
  CHECK(app::to_step_name(SetupStep::joining) == "joining");
  CHECK(app::to_step_name(SetupStep::done) == "done");
}

TEST_CASE("a link that comes up late (after the timeout, on the list or the password page) ends setup") {
  for (SetupStep s : {SetupStep::wifi_list, SetupStep::wifi_password, SetupStep::wifi_unusable, SetupStep::joining}) {
    for (bool synced : {false, true}) {
      const SetupState state = app::next_setup_state(step(s, synced), app::LinkConnected{});
      CHECK(state.step == SetupStep::done);
      CHECK(state.is_clock_synced == synced);
    }
  }
}

TEST_CASE("a timed-out join, then the link connects: done") {
  SetupState state = app::next_setup_state(step(SetupStep::joining), app::JoinTimedOut{});
  CHECK(state.step == SetupStep::wifi_unusable);
  CHECK(app::next_setup_state(state, app::LinkConnected{}).step == SetupStep::done);
}

TEST_CASE("a saved network at boot that fails, is refused or gets no answer goes to done (HOME), never to the list") {
  const std::array<app::SetupEvent, 3> endings{app::JoinDone{JoinResult::wrong_password},
                                               app::JoinDone{JoinResult::failed}, app::JoinTimedOut{}};
  for (const app::SetupEvent& ending : endings) {
    SetupState state = app::next_setup_state(SetupState{}, app::BootWithNetwork{});
    REQUIRE(state.step == SetupStep::joining);
    CHECK(app::next_setup_state(state, ending).step == SetupStep::done);
  }
}

namespace {

SetupState joining_after_password() {
  SetupState state = app::next_setup_state(SetupState{}, app::BootWithoutNetwork{});
  state = app::next_setup_state(state, app::NetworkPicked{true});
  state = app::next_setup_state(state, app::PasswordEntered{});
  REQUIRE(state.step == SetupStep::joining);
  return state;
}

}  // namespace

TEST_CASE("a refused password returns to the password page") {
  CHECK(app::next_setup_state(joining_after_password(), app::JoinDone{JoinResult::wrong_password}).step ==
        SetupStep::wifi_password);
}

TEST_CASE("a failed or timed-out password join shows the can't-join page") {
  for (const app::SetupEvent& ending : std::array<app::SetupEvent, 2>{app::JoinDone{JoinResult::failed}, app::JoinTimedOut{}}) {
    CHECK(app::next_setup_state(joining_after_password(), ending).step == SetupStep::wifi_unusable);
  }
}

TEST_CASE("an open network's refusal shows the can't-join page") {
  SetupState state = app::next_setup_state(SetupState{}, app::BootWithoutNetwork{});
  state = app::next_setup_state(state, app::NetworkPicked{false});
  REQUIRE(state.step == SetupStep::joining);
  CHECK(app::next_setup_state(state, app::JoinDone{JoinResult::wrong_password}).step == SetupStep::wifi_unusable);
}

TEST_CASE("TRY AGAIN joins again; elsewhere it changes nothing") {
  CHECK(app::next_setup_state(step(SetupStep::wifi_unusable), app::TryAgain{}).step == SetupStep::joining);
  for (SetupStep s : {SetupStep::wifi_list, SetupStep::wifi_password, SetupStep::joining, SetupStep::done}) {
    CHECK(app::next_setup_state(step(s), app::TryAgain{}).step == s);
  }
}

TEST_CASE("TRY AGAIN after a refused password join keeps it a password join") {
  SetupState state = app::next_setup_state(joining_after_password(), app::JoinDone{JoinResult::failed});
  state = app::next_setup_state(state, app::TryAgain{});
  REQUIRE(state.step == SetupStep::joining);
  CHECK(app::next_setup_state(state, app::JoinDone{JoinResult::wrong_password}).step == SetupStep::wifi_password);
}

TEST_CASE("an open network picked after a password join is not a password join") {
  SetupState state = joining_after_password();
  state.step = SetupStep::wifi_list;
  state = app::next_setup_state(state, app::NetworkPicked{false});
  CHECK(app::next_setup_state(state, app::JoinDone{JoinResult::wrong_password}).step == SetupStep::wifi_unusable);
}
