#include "suggestion/model/suggestion.h"

#include <doctest/doctest.h>

#include <vector>

#include "history/model/home_summary.h"
#include "history_test_support.h"

using exercises::MuscleGroup;
using suggestion::Reason;
using suggestion::suggest_next;
using namespace test_support;

namespace {

constexpr int64_t kHour = 3'600'000;
const int64_t kNow = make_december_ms(24);

struct Seeds {
  history::TrainingState state = make_seed_state();
  journal::RecordId a = state.routines[0].id;
  journal::RecordId b = state.routines[1].id;
};

// No seed routines, no rotation.
history::TrainingState make_bare_state() {
  history::TrainingState state;
  state.settings = history::make_seed_settings();
  return state;
}

}  // namespace

TEST_CASE("suggestion.rotation_starts_at_the_first") {
  Seeds seeds;
  const auto next = suggest_next(seeds.state, kNow);
  REQUIRE(next.has_value());
  CHECK(next->routine_id == seeds.a);
  CHECK(next->variant_index == 0);
  CHECK(next->reason == Reason::next_in_rotation);
  CHECK(next->rested_groups.empty());
  CHECK(next->rested_days == 0);
}

TEST_CASE("suggestion.rotation_alternates_routines_and_variants") {
  Seeds seeds;
  add_done(seeds.state, seeds.a, 0, make_december_ms(19));
  auto next = suggest_next(seeds.state, kNow);
  CHECK(next->routine_id == seeds.b);
  CHECK(next->variant_index == 0);
  add_done(seeds.state, seeds.b, 0, make_december_ms(21));
  next = suggest_next(seeds.state, kNow);
  CHECK(next->routine_id == seeds.a);
  CHECK(next->variant_index == 1);
  add_done(seeds.state, seeds.a, 1, make_december_ms(22));
  add_done(seeds.state, seeds.b, 1, make_december_ms(23));
  next = suggest_next(seeds.state, kNow);
  CHECK(next->routine_id == seeds.a);
  CHECK(next->variant_index == 0);
}

TEST_CASE("suggestion.rotation_skips_sessions_and_routines_outside_it") {
  auto state = make_bare_state();
  const auto a = add_routine(state, {MuscleGroup::core});
  const auto b = add_routine(state, {MuscleGroup::core});
  const auto c = add_routine(state, {MuscleGroup::core});
  const auto outside = add_routine(state, {MuscleGroup::core});
  state.rotation.routine_ids = {a, b, c};
  add_done(state, b, -1, make_december_ms(21));
  add_done(state, outside, -1, make_december_ms(22));
  add_session(state, make_december_ms(23), c);  // no set: not counted
  CHECK(suggest_next(state, kNow)->routine_id == c);
  CHECK(suggest_next(state, kNow)->variant_index == -1);
  state.routines[2].is_hidden = true;  // c
  CHECK(suggest_next(state, kNow)->routine_id == a);
  // The last one was hidden since: the rotation goes on from its place.
  state.routines[2].is_hidden = false;
  state.routines[1].is_hidden = true;  // b
  CHECK(suggest_next(state, kNow)->routine_id == c);
}

TEST_CASE("suggestion.add_core_when_due_and_the_pick_has_none") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  const auto core = add_routine(state, {MuscleGroup::core});
  state.rotation.routine_ids = {press};
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation_add_core);
  add_done(state, core, -1, make_december_ms(20));  // last week
  add_done(state, core, -1, make_december_ms(21));
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation_add_core);
  add_done(state, core, -1, make_december_ms(22));
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation);
}

TEST_CASE("suggestion.most_rested_wins") {
  Seeds seeds;
  seeds.state.rotation.routine_ids.clear();
  add_done(seeds.state, seeds.a, 0, kNow - 5 * 24 * kHour);
  add_done(seeds.state, seeds.b, 0, kNow - 24 * kHour);
  const auto next = suggest_next(seeds.state, kNow);
  REQUIRE(next.has_value());
  CHECK(next->routine_id == seeds.a);
  CHECK(next->variant_index == 1);
  CHECK(next->reason == Reason::rested);
  // Traps were never trained: rested, but with no days, so not named.
  CHECK(next->rested_groups == std::vector<MuscleGroup>{MuscleGroup::quads, MuscleGroup::chest});
  CHECK(next->rested_days == 5);
}

TEST_CASE("suggestion.not_done_yet") {
  Seeds seeds;
  seeds.state.rotation.routine_ids.clear();
  const auto next = suggest_next(seeds.state, kNow);
  CHECK(next->routine_id == seeds.a);  // A1 has more groups than B1
  CHECK(next->variant_index == 0);
  CHECK(next->reason == Reason::not_done_yet);
  CHECK(next->rested_groups.empty());
}

TEST_CASE("suggestion.rested_from_48_hours_and_two_groups_longest_first") {
  auto state = make_bare_state();
  const auto three = add_routine(state, {MuscleGroup::back, MuscleGroup::biceps, MuscleGroup::traps});
  const auto& entries = state.routines[0].entries;
  const int64_t ages[] = {48, 100, 72};  // back, biceps, traps
  for (size_t i = 0; i < 3; ++i) {
    const int64_t at = kNow - ages[i] * kHour;
    add_set(state, add_session(state, at, three), entries[i].exercise_id, at);
  }
  auto next = suggest_next(state, kNow);
  CHECK(next->rested_groups == std::vector<MuscleGroup>{MuscleGroup::biceps, MuscleGroup::traps});
  CHECK(next->rested_days == 3);
  // A millisecond short of 48 h is not rested; one dated group is named alone.
  state.sets[0].logged_at_ms = kNow - 48 * kHour + 1;
  state.sets[1].logged_at_ms = kNow - kHour;
  next = suggest_next(state, kNow);
  CHECK(next->rested_groups == std::vector<MuscleGroup>{MuscleGroup::traps});
  CHECK(next->rested_days == 3);
}

TEST_CASE("suggestion.tie_goes_to_the_one_done_longest_ago_never_first") {
  auto state = make_bare_state();
  const auto first = add_routine(state, {MuscleGroup::chest});
  const auto second = add_routine(state, {MuscleGroup::back});
  add_done(state, second, -1, make_december_ms(18));
  add_done(state, first, -1, make_december_ms(19));
  // Core is due, but neither has it.
  auto next = suggest_next(state, kNow);
  CHECK(next->routine_id == second);
  CHECK(next->reason == Reason::rested);
  const auto never = add_routine(state, {MuscleGroup::quads});
  next = suggest_next(state, kNow);
  CHECK(next->routine_id == never);
  CHECK(next->reason == Reason::not_done_yet);
}

TEST_CASE("suggestion.core_due_breaks_a_tie") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  const auto core = add_routine(state, {MuscleGroup::core});
  add_done(state, press, -1, make_december_ms(19));
  add_done(state, core, -1, make_december_ms(21));
  auto next = suggest_next(state, kNow);
  CHECK(next->routine_id == core);
  CHECK(next->reason == Reason::core_due);
  // Core won anyway as the one done longest ago: the reason is not core.
  state.sessions[0].started_at_ms = make_december_ms(22);
  state.sets[0].logged_at_ms = make_december_ms(22);
  next = suggest_next(state, kNow);
  CHECK(next->routine_id == core);
  CHECK(next->reason == Reason::rested);
}

TEST_CASE("suggestion.hidden_exercises_are_not_part_of_a_routine") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest, MuscleGroup::core});
  state.rotation.routine_ids = {press};
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation);
  state.exercises[1].is_hidden = true;
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation_add_core);
}

TEST_CASE("suggestion.rested_days_are_calendar_days_as_on_home") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  add_done(state, press, -1, make_december_ms(21, 20));  // Monday evening
  const int64_t now = make_december_ms(24, 7);           // Thursday morning
  CHECK(suggest_next(state, now)->rested_days == 3);
  CHECK(history::make_home_summary(state, {now, false}).days_since_last == 3);
}

TEST_CASE("suggestion.rested_days_count_from_the_sessions_day") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  const auto late = add_session(state, make_december_ms(20, 23, 30), press);
  add_set(state, late, state.routines[0].entries[0].exercise_id, make_december_ms(21, 0, 40));
  CHECK(suggest_next(state, make_december_ms(24, 7))->rested_days == 4);
}

TEST_CASE("suggestion.no_reason_when_nothing_is_rested") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  const auto row = add_routine(state, {MuscleGroup::back});
  add_done(state, row, -1, kNow - 30 * kHour);
  add_done(state, press, -1, kNow - 20 * kHour);
  const auto next = suggest_next(state, kNow);
  REQUIRE(next.has_value());
  CHECK(next->routine_id == row);
  CHECK(next->reason == Reason::none);
  CHECK(next->rested_groups.empty());
  CHECK(next->rested_days == 0);
}

TEST_CASE("suggestion.no_reason_when_the_rested_groups_have_no_days") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest, MuscleGroup::traps});
  const auto done = add_session(state, kNow - kHour, press);
  add_set(state, done, state.routines[0].entries[0].exercise_id, kNow - kHour);  // traps never
  const auto next = suggest_next(state, kNow);
  CHECK(next->reason == Reason::none);
  CHECK(next->rested_days == 0);
}

TEST_CASE("suggestion.a_hidden_exercises_sets_still_count") {
  auto state = make_bare_state();
  const auto press = add_routine(state, {MuscleGroup::chest});
  const auto core = add_routine(state, {MuscleGroup::core});
  state.rotation.routine_ids = {press};
  add_done(state, core, -1, make_december_ms(21));
  add_done(state, core, -1, make_december_ms(23, 13));
  state.exercises[1].is_hidden = true;  // the core exercise, deleted since
  CHECK(suggest_next(state, kNow)->reason == Reason::next_in_rotation);
  // Its muscle group is still tired, too.
  state.rotation.routine_ids.clear();
  const auto other_core = add_routine(state, {MuscleGroup::core});
  state.routines[0].is_hidden = true;  // press
  state.routines[1].is_hidden = true;  // core
  add_done(state, other_core, -1, make_december_ms(19));
  CHECK(suggest_next(state, kNow)->reason == Reason::none);
}

TEST_CASE("suggestion.no_visible_routine") {
  CHECK_FALSE(suggest_next(make_bare_state(), kNow).has_value());
  Seeds seeds;
  for (auto& routine : seeds.state.routines) routine.is_hidden = true;
  CHECK_FALSE(suggest_next(seeds.state, kNow).has_value());
}

TEST_CASE("suggestion.a_routine_with_nothing_to_show_is_never_offered") {
  Seeds seeds;
  for (auto& exercise : seeds.state.exercises) exercise.is_hidden = true;
  CHECK_FALSE(suggestion::is_startable(seeds.state, seeds.state.routines[0]));
  CHECK_FALSE(suggest_next(seeds.state, kNow).has_value());

  auto state = make_bare_state();
  const auto empty = add_routine(state, {});
  const auto full = add_routine(state, {MuscleGroup::core});
  state.rotation.routine_ids = {empty, full};
  CHECK(suggest_next(state, kNow)->routine_id == full);
  state.rotation.routine_ids = {empty};
  CHECK(suggest_next(state, kNow)->routine_id == full);  // most rested, the empty one left out
}

TEST_CASE("suggestion.a_variant_with_nothing_to_show_is_passed_over") {
  auto state = make_bare_state();
  const auto id = add_routine(state, {});
  const auto kept = add_exercise(state, MuscleGroup::chest);
  const auto gone = add_exercise(state, MuscleGroup::core);
  state.exercises.back().is_hidden = true;
  state.routines[0].variants = {{{.exercise_id = kept}}, {{.exercise_id = gone}}};
  add_done(state, id, 0, make_december_ms(21));
  // A2 is next, and its only exercise was deleted: START would open nothing.
  CHECK(suggestion::get_next_variant(state, state.routines[0]) == 0);
  CHECK(suggest_next(state, kNow)->variant_index == 0);
}
