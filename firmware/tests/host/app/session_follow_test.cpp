// The open session screen following another device (spec "Following what was done on another device"); the screen
// itself needs LVGL, so the sim drives it (session.follow).
#include "app/model/session_follow.h"

#include <doctest/doctest.h>

#include <optional>
#include <string>

#include "app/model/running_rest.h"
#include "live_fixture_support.h"

using namespace live_fixture;

namespace {

// Namespace scope runs before doctest: no REQUIRE here.
const journal::RecordId kRoutineA = journal::RecordId::parse_hex(hex("a", 1)).value();
const journal::RecordId kRoutineB = journal::RecordId::parse_hex(hex("a", 2)).value();
const journal::RecordId kBench = journal::RecordId::parse_hex(hex("e", 1)).value();  // A: 3 sets
const journal::RecordId kRow = journal::RecordId::parse_hex(hex("e", 2)).value();    // A: 2 sets
const journal::RecordId kFly = journal::RecordId::parse_hex(hex("e", 3)).value();    // A, variant 1: 2 sets

struct Rig {
  Rig() {
    world.store.apply(make_record(R"({"id":")" + hex("5", 1) + R"(","kind":"session","changed_at_ms":)" +
                                  std::to_string(kT0) + R"(,"data":{"routine_id":")" + kRoutineA.to_hex() +
                                  R"(","variant":1,"started_at_ms":)" + std::to_string(kT0) +
                                  R"(,"day":"2026-12-21"}})"));
    world.finish();
  }
  const history::TrainingState& state() const { return world.store.get_state(); }
  session::LiveState shown() const { return app::decide_live_state(state(), now_ms); }
  journal::RecordId session_id() const { return make_record_id(hex("5", 1)); }
  // Another device's set, pulled.
  void pull_set(const journal::RecordId& exercise) {
    now_ms += 30'000;
    world.store.apply(make_record(R"({"id":")" + hex("5e", ++count) + R"(","kind":"set","changed_at_ms":)" +
                                  std::to_string(now_ms) + R"(,"data":{"session_id":")" + session_id().to_hex() +
                                  R"(","exercise_id":")" + exercise.to_hex() +
                                  R"(","set_no":1,"weight_g":50000,"reps":10,"logged_at_ms":)" +
                                  std::to_string(now_ms) + "}}"));
  }
  // A set logged here.
  session::LoggedSet log_here(const journal::RecordId& exercise) {
    now_ms += 30'000;
    std::optional<shared::Result<session::LoggedSet>> answer;
    world.store.log_set({.routine_id = kRoutineA,
                         .variant_index = 0,
                         .exercise_id = exercise,
                         .weight_g = 50000,
                         .reps = 10,
                         .is_join_decided = true,
                         .join_session_id = session_id()},
                        {now_ms, false}, [&](shared::Result<session::LoggedSet> result) { answer = result; });
    world.scheduler.run_due();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
    return **answer;
  }
  World world;
  app::SessionFollow follow;
  unsigned count = 0;
  int64_t now_ms = kT0;
};

}  // namespace

TEST_CASE("session: a later set from another device moves the selection to next") {
  Rig rig;
  rig.follow.seed(rig.shown());
  rig.pull_set(kBench);
  CHECK(rig.follow.take_selection(rig.shown(), rig.state()) == kBench);  // 1 of 3: the same exercise
  CHECK_FALSE(rig.follow.take_selection(rig.shown(), rig.state()).has_value());  // seen: no second move
  rig.pull_set(kBench);
  rig.pull_set(kBench);  // Bench done
  CHECK(rig.follow.take_selection(rig.shown(), rig.state()) == kFly);  // the first open row (variant 1's)
}

TEST_CASE("session: a set from another device moves the selection also on an exercise with rest 0") {
  Rig rig;
  rig.world.store.apply(make_record(R"({"id":")" + kBench.to_hex() + R"(","kind":"exercise","changed_at_ms":5,)"
                                    R"("data":{"name":"Bench","primary":"chest","secondary":[],"equipment":"barbell",)"
                                    R"("sets":3,"reps":10,"rest_s":0}})"));
  rig.world.store.apply(make_record(R"({"id":")" + kRoutineA.to_hex() + R"(","kind":"routine","changed_at_ms":5,)"
                                    R"("data":{"name":"A","short":"A","type":"push","note":"","items":[{"exercise_id":")" +
                                    kBench.to_hex() + R"(","sets":3,"reps":10,"rest_s":0}],"variants":[]}})"));
  rig.follow.seed(rig.shown());
  rig.pull_set(kBench);
  REQUIRE(rig.shown().session.has_value());
  CHECK_FALSE(rig.shown().session->rest_set_id.has_value());  // no rest showing
  CHECK(rig.follow.take_selection(rig.shown(), rig.state()) == kBench);
}

TEST_CASE("session: an undo here does not move the selection") {
  Rig rig;
  rig.pull_set(kBench);
  const auto own = rig.log_here(kRow);
  rig.follow.seed(rig.shown());
  rig.world.store.hide_set(own.id, {rig.now_ms + 1'000, false}, [](auto) {});
  rig.world.scheduler.run_due();
  REQUIRE(rig.shown().session->last_set_id == make_record_id(hex("5e", 1)));  // the earlier set is last again
  CHECK_FALSE(rig.follow.take_selection(rig.shown(), rig.state()).has_value());
}

TEST_CASE("session: opening does not move it") {
  Rig rig;
  rig.pull_set(kBench);
  rig.follow.seed(rig.shown());  // opened after the iPad's set
  CHECK_FALSE(rig.follow.take_selection(rig.shown(), rig.state()).has_value());
}

TEST_CASE("session: an own set leaves it") {
  Rig rig;
  rig.follow.seed(rig.shown());
  rig.log_here(kRow);
  CHECK_FALSE(rig.follow.take_selection(rig.shown(), rig.state()).has_value());
  rig.pull_set(kBench);  // then the iPad's: it moves
  CHECK(rig.follow.take_selection(rig.shown(), rig.state()).has_value());
}

TEST_CASE("session: a last set not in the store yet (the live message before its pull) moves it") {
  Rig rig;
  session::LiveState live = rig.shown();
  rig.follow.seed(live);
  live.session.emplace();
  live.session->id = rig.session_id();
  live.session->routine_id = kRoutineA;
  live.session->last_set_id = make_record_id(hex("5e", 77));
  live.session->last_logged_at_ms = kT0 + 5'000;
  live.session->next_exercise_id = kRow;
  CHECK(rig.follow.take_selection(live, rig.state()) == kRow);
}

TEST_CASE("session: the shown variant switches the open screen, not during an own variant write") {
  Rig rig;
  rig.pull_set(kBench);
  session::LiveState shown = rig.shown();
  REQUIRE(shown.session.has_value());
  shown.session->variant_index = 1;
  CHECK(app::take_shown_variant(shown, kRoutineA, false) == 1);
  CHECK_FALSE(app::take_shown_variant(shown, kRoutineA, true).has_value());  // the own write's variant stays
  CHECK_FALSE(app::take_shown_variant(shown, kRoutineB, false).has_value());  // another routine's screen
}

TEST_CASE("session: the screen ends at the shown ends_at_ms") {
  Rig rig;
  rig.pull_set(kBench);
  const int64_t ends_at = rig.shown().session->ends_at_ms;
  rig.now_ms = ends_at - 1;
  CHECK(app::find_screen_session(rig.shown(), kRoutineA) != nullptr);
  CHECK(app::find_screen_session(rig.shown(), kRoutineB) == nullptr);
  rig.now_ms = ends_at;
  CHECK(app::find_screen_session(rig.shown(), kRoutineA) == nullptr);
}
