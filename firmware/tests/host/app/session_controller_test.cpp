// What the session screen's controller does with the synced rest end (plan 6d), over the real store and journal: the
// controller itself needs LVGL, so its screen is driven in the sim (session.rest, session.rest_synced).
#include <doctest/doctest.h>

#include <optional>

#include "app/service/rest_minute.h"
#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "history/service/training_store.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "routines/model/routine_record.h"
#include "session/model/rest_timer.h"
#include "session/model/session_record.h"

namespace {

using journal::Record;
using journal::RecordId;

constexpr int64_t kNow = journal::kBuildFloorUnixMs + 3'600'000;
constexpr int32_t kRestS = 90;

RecordId make_writer(char digit) { return RecordId::parse_hex(std::string(32, digit)).value(); }

// One set logged at kNow, then the screen's reads and writes.
struct Workout {
  Workout() {
    history::load_seeds(store);
    REQUIRE(journal.open([] { return make_writer('d'); }, [this](const Record& record) { store.apply(record); })
                .has_value());
    store.finish_load();
    const auto& routine = store.get_state().routines.front();
    store.log_set({.routine_id = routine.id,
                   .variant_index = 0,
                   .exercise_id = routine.entries.front().exercise_id,
                   .weight_g = 8000,
                   .reps = 10},
                  {kNow, false}, [](auto) {});
    scheduler.run_due();
    REQUIRE(store.get_state().sets.size() == 1);
  }
  const session::Session& session() const { return store.get_state().sessions.at(0); }
  const session::LoggedSet& last() const { return store.get_state().sets.back(); }
  int64_t rest_end() const { return session::get_rest_end_ms(session().rest, {}, last(), kRestS); }
  int32_t readout(int64_t now_ms) const {
    return session::get_rest(rest_end(), session::get_rest_total_s(rest_end(), last()), now_ms).seconds;
  }
  void add_minute(int64_t now_ms) {
    std::optional<shared::Result<void>> answer;
    store.set_session_rest(session().id, session::add_rest_step(session().rest, last(), kRestS), {now_ms, false},
                           [&](shared::Result<void> result) { answer = result; });
    scheduler.run_due();
    REQUIRE(answer.has_value());
    REQUIRE(answer->has_value());
  }
  // The session as the web app wrote it: another writer's version of this device's record.
  void pull(int64_t changed_at_ms, int64_t ends_at_ms) {
    session::Session changed = session();
    changed.rest = session::RestEnd{last().id, ends_at_ms};
    Record record{.id = changed.id, .kind = journal::RecordKind::session, .changed_at_ms = changed_at_ms,
                  .writer = make_writer('e'), .data = session::encode_session_data(changed)};
    record.kind_name = "session";
    store.store_pulled({record}, [](auto) {});
    scheduler.run_due();
  }
  // An append in flight until the scheduler runs, as a sync pull's.
  void store_pulled_routine() {
    const auto& routine = store.get_state().routines.front();
    Record record{.id = routine.id, .kind = journal::RecordKind::routine, .changed_at_ms = kNow,
                  .writer = make_writer('e'), .data = routines::encode_routine_data(routine)};
    record.kind_name = "routine";
    store.store_pulled({record}, [](auto) {});
  }
  std::vector<Record> read_own_after(uint64_t seq) {
    std::vector<Record> records;
    writer.read_outbox(seq, 100, [&](shared::Result<std::vector<Record>> read) { records = read.value(); });
    scheduler.run_due();
    return records;
  }

  demo::MemoryJournalFiles files;
  FakeScheduler scheduler;
  journal::Journal journal{files, false};
  journal::InlineJournalWriter writer{journal, scheduler};
  history::TrainingStore store{writer};
};

}  // namespace

TEST_CASE("session_controller.a_logged_set_writes_no_rest_end") {
  Workout workout;
  CHECK_FALSE(workout.session().rest.has_value());
  CHECK(workout.rest_end() == kNow + 90'000);
}

TEST_CASE("session_controller.one_more_minute_is_one_session_version") {
  Workout workout;
  const uint64_t before = workout.writer.get_last_seq();
  workout.add_minute(kNow + 10'000);
  CHECK(workout.rest_end() == kNow + 150'000);
  const auto written = workout.read_own_after(before);  // what a push takes
  REQUIRE(written.size() == 1);
  CHECK(written[0].kind == journal::RecordKind::session);
  CHECK_FALSE(written[0].is_hidden);
  CHECK(session::decode_session(written[0])->rest == session::RestEnd{workout.last().id, kNow + 150'000});
  // A variant change after it keeps the rest end.
  workout.store.set_session_variant(workout.session().id, 1, {kNow + 11'000, false}, [](auto) {});
  workout.scheduler.run_due();
  CHECK(workout.session().variant_index == 1);
  CHECK(workout.rest_end() == kNow + 150'000);
}

// A pulled page's append is in flight when +1 MIN is tapped: the store would answer busy, and the tap would be lost.
TEST_CASE("session_controller.a_minute_tapped_during_a_write_is_written_after_it") {
  Workout workout;
  app::RestMinute minute{workout.store};
  int answers = 0;
  const auto on_done = [&](shared::Result<void> written) {
    CHECK(written.has_value());
    ++answers;
  };
  const auto tap = [&] { minute.tap(workout.last(), kRestS, {kNow + 10'000, false}, on_done); };
  const auto poll = [&] { minute.poll(workout.last(), kRestS, {kNow + 10'100, false}, on_done); };

  const uint64_t before = workout.writer.get_last_seq();
  workout.store_pulled_routine();
  REQUIRE(workout.store.is_writing());
  tap();
  tap();  // one minute is kept, not a queue of them
  poll();
  CHECK(answers == 0);
  CHECK(workout.rest_end() == kNow + 90'000);
  workout.scheduler.run_due();
  REQUIRE_FALSE(workout.store.is_writing());
  poll();
  workout.scheduler.run_due();
  poll();
  workout.scheduler.run_due();
  CHECK(answers == 1);
  CHECK(workout.rest_end() == kNow + 150'000);
  CHECK(workout.read_own_after(before).size() == 1);  // the pulled record is not this device's to send
}

// The set logged meanwhile starts its own rest: the minute was for the one before.
TEST_CASE("session_controller.a_kept_minute_is_dropped_when_another_set_is_last") {
  Workout workout;
  app::RestMinute minute{workout.store};
  const auto on_done = [](shared::Result<void>) { FAIL("nothing was to be written"); };
  workout.store_pulled_routine();
  minute.tap(workout.last(), kRestS, {kNow + 10'000, false}, on_done);
  workout.scheduler.run_due();
  session::LoggedSet next = workout.last();
  next.id = make_writer('a');
  minute.poll(next, kRestS, {kNow + 10'100, false}, on_done);
  minute.poll(workout.last(), kRestS, {kNow + 10'200, false}, on_done);
  workout.scheduler.run_due();
  CHECK_FALSE(workout.session().rest.has_value());
}

TEST_CASE("session_controller.pulled rest end moves the countdown") {
  Workout workout;
  CHECK(workout.readout(kNow + 30'000) == 60);
  workout.pull(kNow + 20'000, kNow + 150'000);
  CHECK(workout.readout(kNow + 30'000) == 120);
}

TEST_CASE("session_controller.older rest loses by R9") {
  Workout workout;
  workout.add_minute(kNow + 10'000);
  workout.add_minute(kNow + 20'000);
  workout.pull(kNow + 15'000, kNow + 150'000);
  CHECK(workout.rest_end() == kNow + 210'000);
}
