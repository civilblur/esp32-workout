#include "session/model/session_rules.h"

#include <doctest/doctest.h>

#include <vector>

#include "local_time/model/stockholm_time.h"

using journal::RecordId;
using journal::RecordTime;
using session::LoggedSet;
using session::LogSetRequest;
using session::Session;

namespace {

constexpr int64_t kT = 1798100000000;
constexpr int64_t kGap = 7'200'000;

RecordId make_id(int number) {
  RecordId id;
  id.bytes[14] = static_cast<uint8_t>(number >> 8);
  id.bytes[15] = static_cast<uint8_t>(number);
  return id;
}

const RecordId kRoutineA = make_id(1);
const RecordId kRoutineB = make_id(2);
const RecordId kCurl = make_id(3);
const RecordId kPress = make_id(4);

struct Log {
  std::vector<Session> sessions;
  std::vector<LoggedSet> sets;
  int next_id = 100;

  session::LogSetPlan plan(const LogSetRequest& request, int64_t now_ms) {
    return session::plan_log_set(sessions, sets, request, {now_ms, false}, kGap, [this] { return make_id(++next_id); });
  }
  // Plans and keeps the result.
  LoggedSet log(int64_t now_ms, int32_t weight_g = 8000, int32_t reps = 10, RecordId routine = kRoutineA,
                RecordId exercise = kCurl) {
    auto planned = plan({.routine_id = routine, .exercise_id = exercise, .weight_g = weight_g, .reps = reps}, now_ms);
    if (planned.new_session) {
      planned.new_session->changed_at_ms = now_ms;
      sessions.push_back(*planned.new_session);
    }
    planned.set.changed_at_ms = now_ms;
    sets.push_back(planned.set);
    return planned.set;
  }
  std::optional<RecordId> running(int64_t now_ms) const {
    return session::find_running_session(sessions, sets, now_ms, kGap);
  }
};

}  // namespace

TEST_CASE("session_rules.same_session_until_the_gap") {
  Log log;
  const auto first = log.log(kT);
  const auto request = LogSetRequest{.routine_id = kRoutineA, .exercise_id = kCurl, .weight_g = 8000, .reps = 9};
  const auto within = log.plan(request, kT + 7'199'000);
  CHECK_FALSE(within.new_session.has_value());
  CHECK(within.set.session_id == first.session_id);
  CHECK(within.set.set_number == 2);
  CHECK(within.set.exercise_id == kCurl);
  CHECK(within.set.weight_g == 8000);
  CHECK(within.set.reps == 9);
  CHECK(within.set.logged_at_ms == kT + 7'199'000);

  const auto after = log.plan(request, kT + 7'200'000);
  REQUIRE(after.new_session.has_value());
  CHECK(after.new_session->id != first.session_id);
  CHECK(after.set.session_id == after.new_session->id);
  CHECK(after.set.set_number == 1);
  CHECK(after.new_session->routine_id == kRoutineA);
  CHECK(after.new_session->started_at_ms == kT + 7'200'000);
  CHECK(after.new_session->day == local_time::to_stockholm((kT + 7'200'000) / 1000).date);
}

TEST_CASE("session_rules.another_routine_starts_a_new_session") {
  Log log;
  log.log(kT);
  const auto planned = log.plan({.routine_id = kRoutineB, .variant_index = 1, .exercise_id = kCurl}, kT + 1000);
  REQUIRE(planned.new_session.has_value());
  CHECK(planned.new_session->routine_id == kRoutineB);
  CHECK(planned.new_session->variant_index == 1);
  CHECK(log.plan({.exercise_id = kCurl}, kT + 1000).new_session.has_value());  // no routine is another one too
}

TEST_CASE("session_rules.approximate_time_is_flagged") {
  Log log;
  const auto planned = session::plan_log_set(log.sessions, log.sets, {.exercise_id = kCurl}, {kT, true}, kGap,
                                             [] { return make_id(9); });
  CHECK(planned.set.is_approximate);
  REQUIRE(planned.new_session.has_value());
  CHECK(planned.new_session->is_approximate);
}

TEST_CASE("session_rules.set_numbers_count_visible_sets") {
  Log log;
  const auto first = log.log(kT);
  log.log(kT + 1000, 8000, 10, kRoutineA, kPress);
  CHECK(log.log(kT + 2000).set_number == 2);
  CHECK(session::count_sets_done(log.sets, first.session_id, kCurl) == 2);
  log.sets.back().is_hidden = true;
  CHECK(session::count_sets_done(log.sets, first.session_id, kCurl) == 1);
  CHECK(log.log(kT + 3000).set_number == 2);
}

TEST_CASE("session_rules.logged_exercises_in_first_logged_order") {
  Log log;
  const auto first = log.log(kT);
  log.log(kT + 1000, 8000, 10, kRoutineA, kPress);
  log.log(kT + 2000);
  log.log(kT + 3000, 8000, 10, kRoutineB, kPress);  // another session
  CHECK(session::get_logged_exercise_ids(log.sets, first.session_id) == std::vector<RecordId>{kCurl, kPress});
  log.sets[1].is_hidden = true;  // undone: the press has no set left in it, but stays listed to be logged again
  CHECK(session::get_logged_exercise_ids(log.sets, first.session_id) == std::vector<RecordId>{kCurl, kPress});
  CHECK(session::count_sets_done(log.sets, first.session_id, kPress) == 0);
}

TEST_CASE("session_rules.undone_only_set_is_not_running") {
  Log log;
  log.log(kT);
  CHECK(log.running(kT + 1000) == log.sessions[0].id);
  log.sets[0].is_hidden = true;
  CHECK_FALSE(log.running(kT + 1000).has_value());
  CHECK(log.plan({.routine_id = kRoutineA, .exercise_id = kCurl}, kT + 1000).new_session.has_value());
  CHECK(session::is_session_counted(log.sessions[0], log.sets));
  CHECK_FALSE(session::is_set_counted(log.sets[0], log.sessions, log.sets));
}

TEST_CASE("session_rules.the_newest_session_is_the_running_one") {
  Log log;
  log.log(kT);
  const auto second = log.log(kT + 1000, 8000, 10, kRoutineB);
  CHECK(log.running(kT + 2000) == second.session_id);
  CHECK_FALSE(log.running(kT + 1000 + kGap).has_value());
}

TEST_CASE("session_rules.hidden_session_counts_again_after_a_later_set") {
  Log log;
  log.log(kT);
  log.log(kT + 1000);
  const int64_t hidden_at = kT + 5000;
  log.sessions[0].is_hidden = true;
  log.sessions[0].changed_at_ms = hidden_at;

  CHECK_FALSE(session::is_session_counted(log.sessions[0], log.sets));
  CHECK_FALSE(session::is_set_counted(log.sets[0], log.sessions, log.sets));
  CHECK_FALSE(log.running(kT + 6000).has_value());

  log.sets[1].changed_at_ms = hidden_at - 1;
  CHECK_FALSE(session::is_session_counted(log.sessions[0], log.sets));

  log.sets[1].changed_at_ms = hidden_at + 1;
  CHECK(session::is_session_counted(log.sessions[0], log.sets));
  CHECK(session::is_set_counted(log.sets[0], log.sessions, log.sets));
  CHECK(log.running(kT + 6000) == log.sessions[0].id);

  log.sets[1].is_hidden = true;  // the later change was a delete
  CHECK_FALSE(session::is_session_counted(log.sessions[0], log.sets));
}

TEST_CASE("session_rules.a_set_without_its_session_does_not_count") {
  Log log;
  log.log(kT);
  log.sessions.clear();
  CHECK_FALSE(session::is_set_counted(log.sets[0], log.sessions, log.sets));
  CHECK_FALSE(log.running(kT + 1000).has_value());
}

TEST_CASE("session_rules.prefill_per_set_number") {
  Log log;
  exercises::Exercise curl;
  curl.id = kCurl;
  curl.weight_g = 5000;
  curl.reps = 12;
  const routines::RoutineEntry entry{.exercise_id = kCurl, .reps = 8};

  log.log(kT - 100 * kGap, 20000, 5);  // an older session
  log.log(kT, 15000, 10, kRoutineB);   // last time, in another routine
  log.log(kT + 1000, 14000, 9, kRoutineB);
  log.log(kT + 2000, 30000, 1, kRoutineB, kPress);

  const auto prefill = [&](std::optional<RecordId> current, int32_t number) {
    return session::get_prefill(log.sessions, log.sets, curl, &entry, current, number);
  };
  CHECK(prefill({}, 1).weight_g == 15000);
  CHECK(prefill({}, 1).reps == 10);
  CHECK(prefill({}, 2).weight_g == 14000);
  CHECK(prefill({}, 3).weight_g == 14000);  // it had fewer: its last set
  CHECK(prefill({}, 3).reps == 9);

  // The running session is not "last time", whatever was logged in it.
  const auto today = log.log(kT + 3 * kGap, 17000, 7);
  CHECK(prefill(today.session_id, 1).weight_g == 15000);
  CHECK(prefill(today.session_id, 2).weight_g == 14000);

  log.sets[2].is_hidden = true;  // hidden sets carry nothing
  CHECK(prefill(today.session_id, 2).weight_g == 15000);
}

TEST_CASE("session_rules.prefill_before_the_first_session") {
  Log log;
  exercises::Exercise curl;
  curl.id = kCurl;
  curl.weight_g = 5000;
  curl.reps = 12;
  const routines::RoutineEntry entry{.exercise_id = kCurl, .reps = 8};

  auto prefill = session::get_prefill(log.sessions, log.sets, curl, &entry, {}, 1);
  CHECK(prefill.weight_g == 5000);
  CHECK(prefill.reps == 8);
  CHECK(session::get_prefill(log.sessions, log.sets, curl, nullptr, {}, 1).reps == 12);

  // Only this session has the exercise: its previous set.
  log.log(kT, 6000, 11);
  const auto last = log.log(kT + 1000, 7000, 6);
  prefill = session::get_prefill(log.sessions, log.sets, curl, &entry, last.session_id, 3);
  CHECK(prefill.weight_g == 7000);
  CHECK(prefill.reps == 6);
}

TEST_CASE("session_rules.session_day_past_midnight") {
  Log log;
  const int64_t near_s = kT / 1000;
  const int64_t start = local_time::from_stockholm({2026, 12, 28}, 23 * 60 + 30, 0, near_s) * 1000;
  const int64_t late = local_time::from_stockholm({2026, 12, 29}, 40, 0, near_s) * 1000;
  log.log(start);
  const auto set = log.log(late);
  CHECK(set.session_id == log.sessions[0].id);
  CHECK(log.sessions.size() == 1);
  CHECK(session::get_session_day(log.sessions[0]) == calendar::Date{2026, 12, 28});
}

// The sets come in the order they were logged and are walked from the newest back.
TEST_CASE("session_rules.a_hidden_newest_set_gives_way_to_the_one_before") {
  Log log;
  exercises::Exercise curl;
  curl.id = kCurl;
  const auto older = log.log(kT, 6000, 11);
  const auto newer = log.log(kT + 1000, 7000, 6, kRoutineB);
  log.sets[1].is_hidden = true;
  CHECK(log.running(kT + 2000) == older.session_id);
  CHECK(log.running(kT + 2000) != newer.session_id);
  CHECK(session::get_prefill(log.sessions, log.sets, curl, nullptr, {}, 1).weight_g == 6000);
}

// 00:30 in Stockholm is 23:30 the day before in UTC: the session is the local day's.
TEST_CASE("session_rules.a_set_logged_after_local_midnight_belongs_to_the_new_day") {
  Log log;
  log.log(local_time::from_stockholm({2026, 12, 24}, 30, 0, 0) * 1000);
  REQUIRE(log.sessions.size() == 1);
  CHECK(session::get_session_day(log.sessions[0]) == calendar::Date{2026, 12, 24});
}

TEST_CASE("session_rules.a_set_logged_before_the_pull_takes_the_screens_number") {
  // The server's next set is 3 (the iPad's set 2 is not pulled): LOG SET in that window writes 3, not a second 2.
  Log log;
  const LoggedSet first = log.log(kT);
  const auto joined = log.plan({.routine_id = kRoutineA,
                                .exercise_id = kCurl,
                                .is_join_decided = true,
                                .join_session_id = first.session_id,
                                .set_number = 3},
                               kT + 60'000);
  CHECK_FALSE(joined.new_session.has_value());
  CHECK(joined.set.set_number == 3);
  // Without the screen's number: the board's count.
  CHECK(log.plan({.routine_id = kRoutineA, .exercise_id = kCurl, .is_join_decided = true,
                  .join_session_id = first.session_id},
                 kT + 60'000)
            .set.set_number == 2);
  // A new session starts at 1, whatever number came along.
  CHECK(log.plan({.routine_id = kRoutineA, .exercise_id = kCurl, .is_join_decided = true, .set_number = 3},
                 kT + 60'000)
            .set.set_number == 1);
}
