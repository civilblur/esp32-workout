// What the board shows (spec "Devices"): the server's live state with its own pending writes on top, over the real
// store and journal and the shared fixture's records.
#include "app/service/shown_live_state.h"

#include <doctest/doctest.h>

#include <functional>
#include <optional>
#include <string>

#include "app/model/running_rest.h"
#include "app/service/rest_minute.h"
#include "live_fixture_support.h"
#include "session/model/session_record.h"

using namespace live_fixture;

namespace {

const std::string kDb = "db0000000000000000000000000000d1";
// Namespace scope runs before doctest: no REQUIRE here.
const journal::RecordId kRoutineA = journal::RecordId::parse_hex(hex("a", 1)).value();
const journal::RecordId kRoutineB = journal::RecordId::parse_hex(hex("a", 2)).value();
const journal::RecordId kBench = journal::RecordId::parse_hex(hex("e", 1)).value();  // routine A: 3 sets, rest 90 s
const journal::RecordId kRow = journal::RecordId::parse_hex(hex("e", 2)).value();

struct Rig {
  Rig() {
    world.store.on_own_records = [this](const std::vector<journal::Record>& written) { shown.on_own_records(written); };
    shown.on_changed = [this] { ++change_count; };
    world.finish();
  }
  const history::TrainingState& state() const { return world.store.get_state(); }
  const session::LiveState& get() { return shown.get(state(), now_ms); }

  // Another device's session of `routine` and a set in it, pulled (as a sync page leaves them).
  journal::RecordId pull_session(unsigned n, const journal::RecordId& routine, int64_t started_ms) {
    world.store.apply(make_record(R"({"id":")" + hex("5", n) + R"(","kind":"session","changed_at_ms":)" +
                                  std::to_string(started_ms) + R"(,"data":{"routine_id":")" + routine.to_hex() +
                                  R"(","variant":1,"started_at_ms":)" + std::to_string(started_ms) +
                                  R"(,"day":"2026-12-21"}})"));
    return make_record_id(hex("5", n));
  }
  journal::Record other_set(unsigned n, const journal::RecordId& session, const journal::RecordId& exercise,
                            int64_t at_ms) const {
    return make_record(R"({"id":")" + hex("5e", n) + R"(","kind":"set","changed_at_ms":)" + std::to_string(at_ms) +
                       R"(,"data":{"session_id":")" + session.to_hex() + R"(","exercise_id":")" + exercise.to_hex() +
                       R"(","set_no":1,"weight_g":50000,"reps":10,"logged_at_ms":)" + std::to_string(at_ms) + "}}");
  }
  void pull(const journal::Record& record) { world.store.apply(record); }

  // The server's decision over what the board holds now, stamped.
  session::LiveState server_state(int64_t change_no) const {
    session::LiveState live = app::decide_live_state(state(), now_ms);
    live.db_id = kDb;
    live.change_no = change_no;
    return live;
  }
  void go_online(int64_t change_no) {
    shown.on_channel(true);
    shown.on_live(server_state(change_no));
  }

  // The board's own writes, through the store and its journal.
  session::LoggedSet log(const journal::RecordId& exercise, std::optional<journal::RecordId> routine,
                         std::optional<journal::RecordId> join = std::nullopt, bool is_join_decided = false) {
    std::optional<shared::Result<session::LoggedSet>> answer;
    world.store.log_set({.routine_id = routine,
                         .variant_index = 0,
                         .exercise_id = exercise,
                         .weight_g = 50000,
                         .reps = 10,
                         .is_join_decided = is_join_decided,
                         .join_session_id = join},
                        {now_ms, false}, [&](shared::Result<session::LoggedSet> result) { answer = result; });
    world.scheduler.run_due();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
    return **answer;
  }
  void add_minute(const journal::RecordId& session, const journal::RecordId& set) {
    app::RestMinute minute{world.store};
    std::optional<shared::Result<void>> answer;
    minute.tap(session, set, {now_ms, false}, [&](shared::Result<void> result) { answer = result; });
    world.scheduler.run_due();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
  }
  void undo(const journal::RecordId& set) {
    world.store.hide_set(set, {now_ms, false}, [](auto) {});
    world.scheduler.run_due();
  }
  void ack_all(int64_t change_no) {
    acked_seq = world.writer.get_last_seq();
    shown.on_confirmed(change_no, true);
  }

  World world;
  uint64_t acked_seq = 0;
  bool is_pushing = false;
  std::string db_id = kDb;
  app::ShownLiveState shown{{.get_db_id = [this] { return db_id; },
                             .get_acked_seq = [this] { return acked_seq; },
                             .is_pushing = [this] { return is_pushing; },
                             .post_delayed = [this](uint32_t delay_ms, std::function<void()> job) {
                               world.scheduler.post_delayed_job(delay_ms, std::move(job));
                             }}};
  int change_count = 0;
  int64_t now_ms = kT0 + 10'000;
};

}  // namespace

TEST_CASE("shown live state: online, the live state") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  session::LiveState live = rig.server_state(7);
  live.session->rest_ends_at_ms += 12'345;  // the server's word, not the board's records
  rig.shown.on_channel(true);
  CHECK_FALSE(rig.shown.is_online());  // no live message yet
  rig.shown.on_live(live);
  CHECK(rig.shown.is_online());
  CHECK(rig.get() == live);
  CHECK(rig.change_count >= 2);
}

TEST_CASE("shown live state: offline, its own decision") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  rig.shown.on_channel(false);
  CHECK_FALSE(rig.shown.is_online());
  CHECK(rig.get() == app::decide_live_state(rig.state(), rig.now_ms));
}

TEST_CASE("shown live state: a live message of another database is ignored") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.shown.on_channel(true);
  session::LiveState other = rig.server_state(7);
  other.db_id = "db0000000000000000000000000000d2";
  rig.shown.on_live(other);
  CHECK_FALSE(rig.shown.is_online());
}

TEST_CASE("shown live state: a pending +1 MIN adds to the live rest") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  const int64_t end = rig.get().session->rest_ends_at_ms;
  const auto target = app::find_rest_target(rig.get());
  REQUIRE(target.has_value());
  rig.add_minute(target->session_id, target->set_id);
  CHECK(rig.get().session->rest_ends_at_ms == end + 60'000);
  CHECK(rig.get().session->rest_total_ms == 90'000 + 60'000);
}

TEST_CASE("shown live state: a pending own set replaces last set, rest and next") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  rig.now_ms = kT0 + 100'000;
  const auto own = rig.log(kBench, kRoutineA, s1, true);
  CHECK(own.session_id == s1);
  const auto& shown = *rig.get().session;
  CHECK(shown.id == s1);
  CHECK(shown.last_set_id == own.id);
  CHECK(shown.rest_ends_at_ms == rig.now_ms + 90'000);
  CHECK(shown.next_exercise_id == kBench);
  CHECK(shown.next_set_no == 3);
}

TEST_CASE("shown live state: plain live once confirmed and caught up") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  rig.add_minute(s1, make_record_id(hex("5e", 1)));
  REQUIRE(rig.shown.get_pending_count() == 1);
  rig.ack_all(8);
  CHECK(rig.shown.get_pending_count() == 1);  // the live message has not reached 8 yet
  session::LiveState live = rig.server_state(8);  // the server's decision with the minute (the board holds it too)
  rig.shown.on_live(live);
  CHECK(rig.shown.get_pending_count() == 0);
  CHECK(rig.get() == live);
}

TEST_CASE("shown live state: an acknowledged push above the live number stays pending until a live message reaches it") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  const int64_t end = rig.get().session->rest_ends_at_ms;
  rig.add_minute(s1, make_record_id(hex("5e", 1)));
  rig.ack_all(50);
  rig.shown.on_live(rig.server_state(49));  // decided before the push: without the minute
  rig.shown.on_live([&] {
    session::LiveState stale = rig.server_state(49);
    stale.session->rest_ends_at_ms = end;
    stale.session->rest_total_ms = 90'000;
    return stale;
  }());
  CHECK(rig.get().session->rest_ends_at_ms == end + 60'000);  // still on top
  session::LiveState caught_up = rig.server_state(50);
  rig.shown.on_live(caught_up);
  CHECK(rig.shown.get_pending_count() == 0);
  CHECK(rig.get().session->rest_ends_at_ms == end + 60'000);  // now the server's own
}

TEST_CASE("shown live state: a pending undo of a set that is not the last set lowers next's set_no") {
  Rig rig;
  rig.now_ms = kT0;
  const auto own = rig.log(kBench, kRoutineA);  // the board's first set starts the session
  rig.ack_all(5);
  rig.now_ms = kT0 + 30'000;
  rig.pull(rig.other_set(2, own.session_id, kBench, rig.now_ms));  // the iPad's set: the last
  rig.go_online(6);
  REQUIRE(rig.shown.get_pending_count() == 0);
  REQUIRE(rig.get().session->next_set_no == 3);
  rig.undo(own.id);
  CHECK(rig.get().session->last_set_id == make_record_id(hex("5e", 2)));  // the server's last set stays
  CHECK(rig.get().session->next_exercise_id == kBench);
  CHECK(rig.get().session->next_set_no == 2);
}

TEST_CASE("shown live state: a pending own set earlier than the last set raises next's set_no") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.now_ms = kT0 + 60'000;
  rig.pull(rig.other_set(1, s1, kBench, rig.now_ms));
  rig.go_online(7);
  REQUIRE(rig.get().session->next_set_no == 2);
  // Logged at an earlier time (the board's clock behind): it counts, it is not the last.
  rig.now_ms = kT0 + 30'000;
  rig.log(kBench, kRoutineA, s1, true);
  rig.now_ms = kT0 + 61'000;
  CHECK(rig.get().session->last_set_id == make_record_id(hex("5e", 1)));
  CHECK(rig.get().session->next_set_no == 3);
}

TEST_CASE("session: +1 MIN right after a live message, before its pull, names the live set and does not flash back") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  const journal::Record ipad_set = rig.other_set(1, s1, kBench, kT0);
  // The server's state with the iPad's set; the board has not pulled the set yet.
  rig.shown.on_channel(true);
  {
    World server;
    server.store.apply(make_record(R"({"id":")" + s1.to_hex() + R"(","kind":"session","changed_at_ms":)" +
                                   std::to_string(kT0) + R"(,"data":{"routine_id":")" + kRoutineA.to_hex() +
                                   R"(","variant":1,"started_at_ms":)" + std::to_string(kT0) +
                                   R"(,"day":"2026-12-21"}})"));
    server.store.apply(ipad_set);
    session::LiveState live = app::decide_live_state(server.finish(), rig.now_ms);
    live.db_id = kDb;
    live.change_no = 7;
    rig.shown.on_live(live);
  }
  REQUIRE(rig.get().session.has_value());
  const auto target = app::find_rest_target(rig.get());
  REQUIRE(target.has_value());
  CHECK(target->set_id == ipad_set.id);
  rig.add_minute(target->session_id, target->set_id);
  CHECK(rig.get().session->rest_ends_at_ms == kT0 + 150'000);
  rig.pull(ipad_set);  // the pull lands
  CHECK(rig.get().session->rest_ends_at_ms == kT0 + 150'000);  // no flash back
  CHECK(rig.state().find_rest_changes(ipad_set.id).size() == 1);
}

TEST_CASE("shown live state: an offline board's newer set moves the server's rest; with an older set the board snaps to the server's") {
  SUBCASE("newer") {
    Rig rig;
    const auto s1 = rig.pull_session(1, kRoutineA, kT0);
    rig.pull(rig.other_set(1, s1, kBench, kT0));
    rig.now_ms = kT0 + 40'000;
    const auto own = rig.log(kRow, kRoutineA);  // offline: joins s1 by the board's own rule
    rig.go_online(7);  // the server's state from before the push
    rig.shown.on_live([&] {
      session::LiveState old = rig.server_state(7);
      old.session->last_set_id = make_record_id(hex("5e", 1));
      old.session->last_exercise_id = kBench;
      old.session->last_logged_at_ms = kT0;
      old.session->rest_set_id = make_record_id(hex("5e", 1));
      old.session->rest_ends_at_ms = kT0 + 90'000;
      return old;
    }());
    CHECK(rig.get().session->last_set_id == own.id);
    CHECK(rig.get().session->rest_ends_at_ms == kT0 + 40'000 + 120'000);
  }
  SUBCASE("older") {
    Rig rig;
    const auto s1 = rig.pull_session(1, kRoutineA, kT0);
    rig.now_ms = kT0 + 10'000;
    rig.log(kRow, kRoutineA, s1, true);  // offline, earlier than the iPad's set below
    rig.now_ms = kT0 + 50'000;
    rig.pull(rig.other_set(1, s1, kBench, rig.now_ms));
    rig.go_online(7);
    rig.shown.on_live([&] {
      session::LiveState server = rig.server_state(7);
      return server;
    }());
    CHECK(rig.get().session->last_set_id == make_record_id(hex("5e", 1)));
    CHECK(rig.get().session->rest_ends_at_ms == kT0 + 50'000 + 90'000);
  }
}

TEST_CASE("session: a set of the live session's routine joins the canonical session; a set of another routine starts its own") {
  Rig rig;
  const auto canonical = make_record_id(hex("5", 9));  // the iPad's session, not pulled here yet
  session::LiveState live;
  live.db_id = kDb;
  live.change_no = 3;
  live.session.emplace();
  live.session->id = canonical;
  live.session->routine_id = kRoutineA;
  live.session->variant_index = 0;
  live.session->started_at_ms = kT0;
  live.session->ends_at_ms = kT0 + 7'200'000;
  live.session->last_set_id = make_record_id(hex("5e", 9));
  live.session->last_exercise_id = kBench;
  live.session->last_logged_at_ms = kT0;
  rig.shown.on_channel(true);
  rig.shown.on_live(live);
  const auto join_a = app::find_join_session(rig.get(), rig.state(), kRoutineA, rig.now_ms);
  CHECK(join_a == canonical);
  const size_t sessions_before = rig.state().sessions.size();
  const auto set_a = rig.log(kBench, kRoutineA, join_a, true);
  CHECK(set_a.session_id == canonical);
  CHECK(rig.state().sessions.size() == sessions_before);  // no session record written
  const auto join_b = app::find_join_session(rig.get(), rig.state(), kRoutineB, rig.now_ms);
  CHECK_FALSE(join_b.has_value());
  const auto set_b = rig.log(kRow, kRoutineB, join_b, true);
  CHECK(set_b.session_id != canonical);
  CHECK(rig.state().sessions.size() == sessions_before + 1);
}

TEST_CASE("shown live state: a live message that lands during the push of a +1 MIN it holds counts that minute once") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  const int64_t end_before = rig.get().session->rest_ends_at_ms;
  rig.add_minute(s1, make_record_id(hex("5e", 1)));
  REQUIRE(rig.get().session->rest_ends_at_ms == end_before + 60'000);
  // The push is in flight; the server's message for change 8 (the minute in it) lands before the reply.
  rig.is_pushing = true;
  session::LiveState covering = rig.server_state(8);  // the board's records hold the minute: the server's answer
  REQUIRE(covering.session->rest_ends_at_ms == end_before + 60'000);
  rig.shown.on_live(covering);
  CHECK(rig.get().session->rest_ends_at_ms == end_before + 60'000);  // held: not +2 min
  // The reply: acked at 8, then the push has ended.
  rig.is_pushing = false;
  rig.ack_all(8);
  rig.shown.on_push_ended();
  CHECK(rig.get().session->rest_ends_at_ms == end_before + 60'000);
  CHECK(rig.shown.get_pending_count() == 0);
}

TEST_CASE("shown live state: acked writes wait for the first live message while the stream is open (reconnect)") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.log(kBench, kRoutineA);
  REQUIRE(rig.shown.get_pending_count() == 1);
  rig.shown.on_channel(true);  // open, no live message yet; the push reply lands first
  rig.ack_all(9);
  CHECK(rig.shown.get_pending_count() == 1);
  rig.shown.on_channel(false);
  rig.ack_all(9);  // offline: in the board's records, kept no longer
  CHECK(rig.shown.get_pending_count() == 0);
}

TEST_CASE("shown live state: a set and its undo read as the undo (the newest version of each record)") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  rig.now_ms += 5'000;
  const session::LoggedSet mine = rig.log(kBench, kRoutineA);
  REQUIRE(rig.get().session->last_set_id == mine.id);
  rig.undo(mine.id);
  CHECK(rig.get().session->last_set_id == make_record_id(hex("5e", 1)));
}

TEST_CASE("shown live state: a set that joins the shown canonical session before the board pulled it shows at once") {
  Rig rig;
  rig.shown.on_channel(true);
  // The server's canonical session of routine A, another device's, not on the board yet.
  session::LiveState live;
  live.db_id = kDb;
  live.change_no = 7;
  auto& other = live.session.emplace();
  other.id = make_record_id(hex("5", 9));
  other.routine_id = kRoutineA;
  other.variant_index = 0;
  other.started_at_ms = kT0;
  other.ends_at_ms = kT0 + 7'200'000;
  other.last_set_id = make_record_id(hex("5e", 9));
  other.last_exercise_id = kBench;
  other.last_logged_at_ms = kT0;
  other.rest_set_id = other.last_set_id;
  other.rest_ends_at_ms = kT0 + 90'000;
  other.rest_total_ms = 90'000;
  other.next_exercise_id = kBench;
  other.next_set_no = 2;
  rig.shown.on_live(live);
  rig.now_ms = kT0 + 30'000;
  const session::LoggedSet mine = rig.log(kBench, kRoutineA, other.id, true);
  const auto& shown = *rig.get().session;
  CHECK(shown.id == other.id);
  CHECK(shown.last_set_id == mine.id);
  CHECK(shown.rest_ends_at_ms == mine.logged_at_ms + 90'000);
  CHECK(shown.next_exercise_id == kBench);
  CHECK(shown.next_set_no == 2);  // the board counts only its own set of the session (it holds none of the other's)
}

TEST_CASE("shown live state: a live message of a database the marks don't name yet is taken once they do") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.db_id = "";  // just paired: no push or pull has named the database yet
  rig.shown.on_channel(true);
  rig.shown.on_live(rig.server_state(7));
  CHECK_FALSE(rig.shown.is_online());
  rig.db_id = kDb;  // the first pull names it
  rig.get();
  CHECK_FALSE(rig.shown.is_online());  // reading changes nothing
  rig.shown.on_marks_written();
  CHECK(rig.shown.is_online());
}

TEST_CASE("shown live state: unpairing, the pending cap and another database's confirm") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  REQUIRE(rig.shown.is_online());
  rig.shown.on_unpaired();
  CHECK_FALSE(rig.shown.is_online());

  std::vector<journal::Record> many;
  for (unsigned n = 0; n < app::ShownLiveState::kMaxPending + 10; ++n) {
    many.push_back(rig.other_set(100 + n, s1, kBench, kT0));
  }
  rig.shown.on_own_records(many);
  CHECK(rig.shown.get_pending_count() == app::ShownLiveState::kMaxPending);

  // Acked at 9, then the database changes (0): nothing it confirmed counts, so a live message at 9 covers none.
  Rig fresh;
  const auto s2 = fresh.pull_session(1, kRoutineA, kT0);
  fresh.pull(fresh.other_set(1, s2, kBench, kT0));
  fresh.shown.on_channel(true);
  fresh.log(kBench, kRoutineA);
  fresh.ack_all(9);
  fresh.shown.on_confirmed(0, false);
  fresh.shown.on_live(fresh.server_state(9));
  CHECK(fresh.shown.get_pending_count() == 1);
}

TEST_CASE("shown live state: a live message held for a slow push is taken after the hold's limit") {
  Rig rig;
  const auto s1 = rig.pull_session(1, kRoutineA, kT0);
  rig.pull(rig.other_set(1, s1, kBench, kT0));
  rig.go_online(7);
  rig.is_pushing = true;  // the POST hangs; the stream goes on
  session::LiveState later = rig.server_state(8);
  later.session->rest_ends_at_ms += 30'000;
  rig.shown.on_live(later);
  rig.world.scheduler.advance_ms(app::ShownLiveState::kMaxHoldMs / 2);
  session::LiveState newest = rig.server_state(9);
  newest.session->rest_ends_at_ms += 45'000;
  rig.shown.on_live(newest);  // the limit counts from the hold's first message
  CHECK(rig.get().change_no == 7);
  rig.world.scheduler.advance_ms(app::ShownLiveState::kMaxHoldMs / 2);
  CHECK(rig.get().change_no == 9);
  CHECK(rig.get().session->rest_ends_at_ms == newest.session->rest_ends_at_ms);
  // A hold that ended by its push's reply: its limit job takes nothing of a later hold early.
  rig.shown.on_live(rig.server_state(10));
  rig.shown.on_push_ended();
  REQUIRE(rig.get().change_no == 10);
  rig.world.scheduler.advance_ms(app::ShownLiveState::kMaxHoldMs - 100);
  rig.shown.on_live(rig.server_state(11));
  rig.world.scheduler.advance_ms(200);
  CHECK(rig.get().change_no == 10);
  rig.world.scheduler.advance_ms(app::ShownLiveState::kMaxHoldMs);
  CHECK(rig.get().change_no == 11);
}
