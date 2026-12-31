#include "history/service/training_store.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "exercises/model/exercise_record.h"
#include "fakes/fake_scheduler.h"
#include "journal/model/seed_records.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/journal.h"
#include "live_fixture_support.h"
#include "session/model/session_record.h"

using demo::MemoryJournalFiles;
using history::TrainingStore;
using journal::Record;
using journal::RecordId;
using journal::RecordKind;
using journal::RecordTime;
using session::LoggedSet;
using session::LogSetRequest;

namespace {

constexpr int64_t kNow = journal::kBuildFloorUnixMs + 3'600'000;
constexpr int64_t kMinute = 60'000;
const char* const kMonth = "2026-12.jl";

journal::WriterId make_writer() { return RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value(); }

// A device from its start: the seeds, the journal replayed into the store.
struct Device {
  explicit Device(MemoryJournalFiles& files) : files_(files), journal(files, false) {
    history::load_seeds(store);
    REQUIRE(journal.open(make_writer, [this](const Record& record) {
      replayed.push_back(record);
      store.apply(record);
    }).has_value());
    store.finish_load();
  }

  LogSetRequest request(int32_t weight_g = 8000) const {
    const auto& routine = store.get_state().routines.front();
    return {.routine_id = routine.id,
            .variant_index = 0,
            .exercise_id = routine.entries.front().exercise_id,
            .weight_g = weight_g,
            .reps = 10};
  }
  // Logs and runs the job; the answer.
  shared::Result<LoggedSet> log(RecordTime now, int32_t weight_g = 8000) {
    std::optional<shared::Result<LoggedSet>> answer;
    store.log_set(request(weight_g), now, [&](shared::Result<LoggedSet> result) { answer = std::move(result); });
    scheduler.run_due();
    REQUIRE(answer.has_value());
    return *answer;
  }
  shared::Result<void> hide(const RecordId& set_id, RecordTime now) {
    std::optional<shared::Result<void>> answer;
    store.hide_set(set_id, now, [&](shared::Result<void> result) { answer = result; });
    scheduler.run_due();
    REQUIRE(answer.has_value());
    return *answer;
  }
  std::string read_month() const { return files_.read_file(kMonth).value_or(""); }

  MemoryJournalFiles& files_;
  FakeScheduler scheduler;
  journal::Journal journal;
  journal::InlineJournalWriter writer{journal, scheduler};
  TrainingStore store{writer};
  std::vector<Record> replayed;
};

size_t count_lines(const std::string& text) {
  size_t count = 0;
  for (const char c : text) count += c == '\n';
  return count;
}

const LoggedSet* find_set(const TrainingStore& store, const RecordId& id) {
  for (const LoggedSet& set : store.get_state().sets) {
    if (set.id == id) return &set;
  }
  return nullptr;
}

Record make_version(Record record, int64_t changed_at_ms, bool is_approx, const std::string& name) {
  record.changed_at_ms = changed_at_ms;
  record.is_approx = is_approx;
  record.writer = make_writer();
  const auto at = record.data.find("\"name\":\"");
  REQUIRE(at != std::string::npos);
  const auto from = at + 8;
  record.data.replace(from, record.data.find('"', from) - from, name);
  return record;
}

Record get_seed_exercise() {
  for (const Record& record : journal::get_seed_records()) {
    if (record.kind == RecordKind::exercise) return record;
  }
  FAIL("no seed exercise");
  return {};
}

}  // namespace

TEST_CASE("training_store.seeds_fill_the_state") {
  MemoryJournalFiles files;
  Device device{files};
  const auto& state = device.store.get_state();
  CHECK(state.exercises.size() == 15);
  CHECK(state.routines.size() == 2);
  CHECK(state.rotation.routine_ids.size() == 2);
  CHECK(state.plates.size() == 2);
  CHECK(state.handles.size() == 1);
  CHECK(state.settings.session_gap_min == 120);
  CHECK(state.find_routine(state.rotation.routine_ids[0]) != nullptr);
  CHECK(state.find_exercise(state.exercises[3].id) == &state.exercises[3]);
  CHECK(state.find_session(RecordId{}) == nullptr);
  CHECK(device.store.get_ignored_count() == 0);
  CHECK(device.store.get_status().state == journal::JournalState::ok);
}

TEST_CASE("training_store.later_version_wins_on_replay") {
  MemoryJournalFiles files;
  Device device{files};
  const Record seed = get_seed_exercise();
  const auto name = [&] { return device.store.get_state().find_exercise(seed.id)->name; };

  device.store.apply(make_version(seed, 5, false, "Edited"));
  CHECK(name() == "Edited");
  device.store.apply(make_version(seed, 5, true, "Approximate tie"));
  CHECK(name() == "Edited");
  device.store.apply(make_version(seed, 3, false, "Older"));
  CHECK(name() == "Edited");
  device.store.apply(seed);
  CHECK(name() == "Edited");
  CHECK(device.store.get_state().exercises.size() == 15);
}

TEST_CASE("training_store.log_set_writes_session_and_set_once") {
  MemoryJournalFiles files;
  Device device{files};
  std::optional<shared::Result<LoggedSet>> answer;
  int changed = 0;
  size_t sets_at_done = 0;
  device.store.on_changed = [&] { ++changed; };
  device.store.log_set(device.request(), {kNow, false}, [&](shared::Result<LoggedSet> result) {
    sets_at_done = device.store.get_state().sets.size();
    answer = std::move(result);
  });
  CHECK(device.store.is_writing());
  CHECK_FALSE(answer.has_value());
  CHECK(device.store.get_state().sets.empty());  // nothing is shown as logged before the append returned
  device.scheduler.run_due();
  CHECK_FALSE(device.store.is_writing());
  REQUIRE(answer.has_value());
  REQUIRE(answer->has_value());
  CHECK(sets_at_done == 1);
  CHECK(changed == 1);
  CHECK((*answer)->seq == 2);
  CHECK(count_lines(device.read_month()) == 2);

  Device reopened{files};
  REQUIRE(reopened.replayed.size() == 2);
  const Record& session_record = reopened.replayed[0];
  const Record& set_record = reopened.replayed[1];
  CHECK(session_record.kind == RecordKind::session);
  CHECK(session_record.changed_at_ms == kNow);
  CHECK(session_record.data.find(R"("day":"2026-12-24")") != std::string::npos);
  CHECK(session_record.data.find(R"("variant":1)") != std::string::npos);
  CHECK(set_record.kind == RecordKind::set);
  CHECK(set_record.data.find(R"("set_no":1)") != std::string::npos);
  CHECK(set_record.data.find(R"("logged_at_ms":)" + std::to_string(kNow)) != std::string::npos);
  CHECK(reopened.store.get_state().sets == device.store.get_state().sets);
  CHECK(reopened.store.get_state().sessions == device.store.get_state().sessions);
  const auto& state = reopened.store.get_state();
  CHECK(history::is_set_counted(state, state.sets[0]));
  CHECK(history::is_session_counted(state, state.sessions[0]));
}

TEST_CASE("training_store.second_log_while_writing_is_refused") {
  MemoryJournalFiles files;
  Device device{files};
  std::vector<shared::Result<LoggedSet>> answers;
  const auto keep = [&](shared::Result<LoggedSet> result) { answers.push_back(std::move(result)); };
  device.store.log_set(device.request(), {kNow, false}, keep);
  device.store.log_set(device.request(), {kNow + 200, false}, keep);
  REQUIRE(answers.size() == 1);  // at once
  CHECK(answers[0].error() == shared::Error::busy);
  CHECK(device.hide(RecordId{}, {kNow, false}).error() == shared::Error::busy);
  REQUIRE(answers.size() == 2);
  REQUIRE(answers[1].has_value());
  CHECK(answers[1]->set_number == 1);
  CHECK(count_lines(device.read_month()) == 2);
  CHECK(device.log({kNow + 2000, false})->set_number == 2);
  CHECK(device.store.get_state().sessions.size() == 1);
}

TEST_CASE("training_store.undo_in_the_same_ms_wins") {
  MemoryJournalFiles files;
  Device device{files};
  const RecordTime now{kNow, false};
  const RecordId id = device.log(now)->id;
  REQUIRE(device.hide(id, now).has_value());
  CHECK(find_set(device.store, id)->is_hidden);
  CHECK(find_set(device.store, id)->changed_at_ms == kNow + 1);

  Device reopened{files};
  CHECK(reopened.store.get_state().sets.size() == 1);
  CHECK(find_set(reopened.store, id)->is_hidden);
  CHECK(find_set(reopened.store, id)->changed_at_ms == kNow + 1);
  CHECK(find_set(reopened.store, id)->logged_at_ms == kNow);
}

TEST_CASE("training_store.hide_set_hides_and_frees_the_number") {
  MemoryJournalFiles files;
  Device device{files};
  device.log({kNow, false});
  const RecordId second = device.log({kNow + kMinute, false})->id;
  REQUIRE(device.hide(second, {kNow + 2 * kMinute, false}).has_value());
  const auto& state = device.store.get_state();
  CHECK(state.sets.size() == 2);
  CHECK_FALSE(history::is_set_counted(state, *find_set(device.store, second)));
  CHECK(device.log({kNow + 3 * kMinute, false})->set_number == 2);
  CHECK(device.hide(RecordId{}, {kNow, false}).error() == shared::Error::not_found);
}

TEST_CASE("training_store.failed_write_leaves_state") {
  MemoryJournalFiles files;
  Device device{files};
  int changed = 0;
  device.store.on_changed = [&] { ++changed; };
  files.set_failing(true);
  CHECK(device.log({kNow, false}).error() == shared::Error::storage_failed);
  CHECK(device.store.get_state().sets.empty());
  CHECK(device.store.get_state().sessions.empty());
  CHECK(changed == 0);
  files.set_failing(false);
  CHECK(device.log({kNow, false})->set_number == 1);
}

TEST_CASE("training_store.full_journal_refuses_the_set") {
  MemoryJournalFiles files;
  Device device{files};
  files.set_capacity(journal::kSetReserveBytes);
  CHECK(device.log({kNow, false}).error() == shared::Error::storage_full);
  CHECK(device.store.get_state().sets.empty());
  CHECK(device.store.get_state().sessions.empty());
}

// The switch is written with the set's reserve: whoever can still log a set can still switch.
TEST_CASE("training_store.nearly_full_journal_takes_the_variant_switch") {
  MemoryJournalFiles files;
  Device device{files};
  device.log({kNow, false});
  files.set_capacity(journal::kEditReserveBytes);  // less than an edit must leave, more than a set must
  std::optional<shared::Result<void>> answer;
  device.store.set_session_variant(device.store.get_state().sessions[0].id, 1, {kNow, false},
                                   [&](shared::Result<void> result) { answer = result; });
  device.scheduler.run_due();
  REQUIRE(answer.has_value());
  CHECK(answer->has_value());
  CHECK(device.store.get_state().sessions[0].variant_index == 1);
}

TEST_CASE("training_store.log_without_clock") {
  MemoryJournalFiles files;
  {
    Device before{files};
    before.log({kNow + 100 * kMinute, false});
  }
  Device device{files};
  const int64_t newest = device.writer.get_newest_change_ms();
  CHECK(newest == kNow + 100 * kMinute);
  const RecordTime now = journal::make_record_time(false, 0, 5000, newest);
  const auto set = device.log(now);
  REQUIRE(set.has_value());
  CHECK(set->is_approximate);
  CHECK(set->logged_at_ms >= newest);

  Device reopened{files};
  const Record& record = reopened.replayed.back();
  CHECK(record.is_approx);
  CHECK(record.changed_at_ms >= newest);
}

TEST_CASE("record_time_is_steady_within_a_run") {
  MemoryJournalFiles files;
  Device device{files};
  const int64_t floor = device.writer.get_newest_change_ms();  // once, at the open
  std::vector<int64_t> times;
  for (const int64_t uptime_min : {30, 32, 34}) {
    times.push_back(device.log(journal::make_record_time(false, 0, uptime_min * kMinute, floor))->logged_at_ms);
  }
  CHECK(times[1] - times[0] == 2 * kMinute);
  CHECK(times[2] - times[1] == 2 * kMinute);
  CHECK(device.store.get_state().sessions.size() == 1);
  CHECK(device.store.get_state().sets.back().set_number == 3);
}

TEST_CASE("training_store.sets_stay_in_time_order") {
  MemoryJournalFiles files;
  Device device{files};
  device.log({kNow + kMinute, false}, 1000);
  device.log({kNow, false}, 2000);  // the clock was set back
  const auto& sets = device.store.get_state().sets;
  REQUIRE(sets.size() == 2);
  CHECK(sets[0].weight_g == 2000);
  CHECK(sets[1].weight_g == 1000);
  Device reopened{files};
  CHECK(reopened.store.get_state().sets == sets);
}

TEST_CASE("training_store.variant_switch_writes_a_new_session_version") {
  MemoryJournalFiles files;
  Device device{files};
  device.log({kNow, false});
  const RecordId id = device.store.get_state().sessions[0].id;
  const auto set_variant = [&](const RecordId& session_id, int32_t variant) {
    std::optional<shared::Result<void>> answer;
    device.store.set_session_variant(session_id, variant, {kNow, false},
                                     [&](shared::Result<void> result) { answer = result; });
    device.scheduler.run_due();
    REQUIRE(answer.has_value());
    return *answer;
  };
  REQUIRE(set_variant(id, 1).has_value());
  CHECK(device.store.get_state().find_session(id)->variant_index == 1);
  CHECK(device.store.get_state().find_session(id)->changed_at_ms == kNow + 1);
  CHECK(device.store.get_state().sets.size() == 1);
  CHECK(set_variant(RecordId{}, 0).error() == shared::Error::not_found);

  Device reopened{files};
  CHECK(reopened.store.get_state().find_session(id)->variant_index == 1);
  CHECK(reopened.store.get_state().sessions.size() == 1);
}

TEST_CASE("training_store.variant_switch_keeps_a_revived_session_counted") {
  MemoryJournalFiles files;
  Device device{files};
  device.log({kNow, false});
  // Deleted on the web app, then a set logged later on the device (R22).
  auto session = device.store.get_state().sessions[0];
  Record deleted{.id = session.id, .kind = RecordKind::session, .changed_at_ms = kNow + 1, .writer = make_writer(),
                 .is_hidden = true, .data = session::encode_session_data(session)};
  auto set = device.store.get_state().sets[0];
  Record later{.id = set.id, .kind = RecordKind::set, .changed_at_ms = kNow + 2, .writer = make_writer(),
               .data = session::encode_set_data(set)};
  device.store.apply(deleted);
  device.store.apply(later);
  const auto& state = device.store.get_state();
  REQUIRE(history::is_session_counted(state, state.sessions[0]));

  std::optional<shared::Result<void>> answer;
  device.store.set_session_variant(session.id, 1, {kNow + kMinute, false},
                                   [&](shared::Result<void> result) { answer = result; });
  device.scheduler.run_due();
  REQUIRE(answer.has_value());
  CHECK(answer->has_value());
  CHECK(state.sessions[0].variant_index == 1);
  CHECK(history::is_session_counted(state, state.sessions[0]));
  CHECK(history::is_set_counted(state, state.sets[0]));
}

TEST_CASE("training_store.save_stamps_every_version") {
  MemoryJournalFiles files;
  Device device{files};
  const Record seed = get_seed_exercise();
  device.store.apply(make_version(seed, kNow + 50, false, "Kept"));
  std::optional<shared::Result<void>> answer;
  // Two edits of one record in one save, both stamped before the kept version: the second still wins.
  device.store.save({make_version(seed, kNow, false, "First"), make_version(seed, kNow, false, "Second")},
                    [&](shared::Result<void> result) { answer = result; });
  device.scheduler.run_due();
  REQUIRE(answer.has_value());
  CHECK(answer->has_value());
  CHECK(device.store.get_state().find_exercise(seed.id)->name == "Second");

  Device reopened{files};
  REQUIRE(reopened.replayed.size() == 2);
  CHECK(reopened.replayed[0].changed_at_ms == kNow + 51);
  CHECK(reopened.replayed[1].changed_at_ms == kNow + 52);
  CHECK(reopened.store.get_state().find_exercise(seed.id)->name == "Second");
}

TEST_CASE("training_store.unknown_kind_is_ignored") {
  MemoryJournalFiles files;
  Device device{files};
  const auto before = device.store.get_state().exercises;
  device.store.apply({.id = make_writer(), .kind = RecordKind::other, .kind_name = "trigger", .changed_at_ms = kNow});
  device.store.apply({.id = make_writer(), .kind = RecordKind::set, .changed_at_ms = kNow});  // no fields: no codec
  CHECK(device.store.get_ignored_count() == 2);
  CHECK(device.store.get_state().exercises == before);
  CHECK(device.store.get_state().sets.empty());
}

TEST_CASE("training_store.make_record_id gives the writer's ids") {
  MemoryJournalFiles files;
  Device device(files);
  const RecordId first = device.store.make_record_id();
  const RecordId second = device.store.make_record_id();
  CHECK(first != second);
  // The writer's ids start with its own first 8 bytes.
  const journal::WriterId writer = make_writer();
  CHECK(std::equal(first.bytes.begin(), first.bytes.begin() + 8, writer.bytes.begin()));
}

namespace {

const RecordId kWebWriter = RecordId::parse_hex("e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5").value();

RecordId make_web_id(uint8_t number) {
  RecordId id = kWebWriter;
  id.bytes[15] = number;
  return id;
}

// A set as the web app writes it: the web writer, no seq.
Record make_web_set(const session::LoggedSet& logged, uint8_t number, int64_t logged_at_ms) {
  session::LoggedSet set = logged;
  set.id = make_web_id(number);
  set.set_number = 2;
  set.logged_at_ms = logged_at_ms;
  return {.id = set.id,
          .kind = RecordKind::set,
          .changed_at_ms = logged_at_ms,
          .writer = kWebWriter,
          .data = session::encode_set_data(set)};
}

shared::Result<int32_t> store_pulled(Device& device, std::vector<Record> records) {
  std::optional<shared::Result<int32_t>> answer;
  device.store.store_pulled(std::move(records), [&](shared::Result<int32_t> result) { answer = result; });
  device.scheduler.run_due();
  REQUIRE(answer.has_value());
  return *answer;
}

}  // namespace

TEST_CASE("training_store.store_pulled_writes_and_applies_a_newer_record") {
  MemoryJournalFiles files;
  Device device{files};
  const auto logged = device.log({kNow, false});
  REQUIRE(logged);
  int changed = 0;
  device.store.on_changed = [&] { ++changed; };
  // Logged before the device's own set: it goes before it.
  const auto stored = store_pulled(device, {make_web_set(*logged, 1, kNow - kMinute)});
  REQUIRE(stored);
  CHECK(*stored == 1);
  CHECK(changed == 1);
  const auto& sets = device.store.get_state().sets;
  REQUIRE(sets.size() == 2);
  CHECK(sets[0].id == make_web_id(1));
  CHECK(sets[1].id == logged->id);
  const std::string month = device.read_month();
  const size_t at = month.find(make_web_id(1).to_hex());
  REQUIRE(at != std::string::npos);
  const size_t start = month.rfind('\n', at) + 1;  // npos + 1: the first line
  const std::string line = month.substr(start, month.find('\n', at) - start);
  CHECK(line.find("\"writer\":\"" + kWebWriter.to_hex() + "\"") != std::string::npos);
  CHECK(line.find("\"seq\"") == std::string::npos);
}

TEST_CASE("training_store.store_pulled_drops_what_is_kept") {
  MemoryJournalFiles files;
  Device device{files};
  const Record seed = get_seed_exercise();
  device.store.apply(make_version(seed, kNow, false, "Kept"));
  const auto before = device.read_month();
  int changed = 0;
  device.store.on_changed = [&] { ++changed; };
  Record older = make_version(seed, kNow - kMinute, false, "Older");
  older.writer = kWebWriter;
  const auto stored = store_pulled(device, {seed, older});
  REQUIRE(stored);
  CHECK(*stored == 0);
  CHECK(changed == 0);
  CHECK(device.read_month() == before);
  CHECK(device.store.get_state().find_exercise(seed.id)->name == "Kept");
}

TEST_CASE("training_store.store_pulled_with_nothing_newer_takes_no_journal_job") {
  MemoryJournalFiles files;
  Device device{files};
  const Record seed = get_seed_exercise();
  device.store.apply(make_version(seed, kNow, false, "Kept"));
  std::optional<shared::Result<int32_t>> answer;
  device.store.store_pulled({seed}, [&](shared::Result<int32_t> result) { answer = result; });
  CHECK_FALSE(device.store.is_writing());  // LOG stays on
  REQUIRE(answer.has_value());             // answered at once: there is no job to wait for
  REQUIRE(answer->has_value());
  CHECK(**answer == 0);
}

TEST_CASE("training_store.store_pulled_leaves_out_unknown_kinds") {
  MemoryJournalFiles files;
  Device device{files};
  const auto stored = store_pulled(device, {{.id = make_web_id(1),
                                             .kind = RecordKind::other,
                                             .kind_name = "trigger",
                                             .changed_at_ms = kNow,
                                             .writer = kWebWriter}});
  REQUIRE(stored);
  CHECK(*stored == 0);
  CHECK(device.read_month().empty());
}

TEST_CASE("training_store.store_pulled_leaves_out_what_its_codec_refuses") {
  MemoryJournalFiles files;
  Device device{files};
  const Record bad{.id = make_web_id(1), .kind = RecordKind::set, .changed_at_ms = kNow, .writer = kWebWriter};
  const int32_t ignored = device.store.get_ignored_count();
  const auto stored = store_pulled(device, {bad});
  REQUIRE(stored);
  CHECK(*stored == 0);
  CHECK(device.store.get_ignored_count() == ignored + 1);
  const auto again = store_pulled(device, {bad});
  REQUIRE(again);
  CHECK(*again == 0);
  CHECK(device.read_month().empty());
}

TEST_CASE("training_store.store_pulled_keeps_the_newer_of_two_in_one_call") {
  MemoryJournalFiles files;
  Device device{files};
  const Record seed = get_seed_exercise();
  Record newer = make_version(seed, kNow + kMinute, false, "Newer");
  Record older = make_version(seed, kNow, false, "Older");
  newer.writer = older.writer = kWebWriter;
  const auto stored = store_pulled(device, {newer, older});
  REQUIRE(stored);
  CHECK(*stored == 1);
  CHECK(device.store.get_state().find_exercise(seed.id)->name == "Newer");
  Device reopened{files};
  CHECK(reopened.store.get_state().find_exercise(seed.id)->name == "Newer");
}

TEST_CASE("training_store.store_pulled_is_busy_while_writing") {
  MemoryJournalFiles files;
  Device device{files};
  device.store.log_set(device.request(), {kNow, false}, [](shared::Result<LoggedSet>) {});
  std::optional<shared::Result<int32_t>> answer;
  device.store.store_pulled({make_version(get_seed_exercise(), kNow, false, "Web")},
                            [&](shared::Result<int32_t> result) { answer = result; });
  REQUIRE(answer.has_value());  // at once
  CHECK(answer->error() == shared::Error::busy);
  device.scheduler.run_due();
}

TEST_CASE("training_store.store_pulled_full_journal_applies_nothing") {
  MemoryJournalFiles files;
  Device device{files};
  files.set_capacity(journal::kEditReserveBytes);
  const auto before = device.store.get_state().exercises;
  Record web = make_version(get_seed_exercise(), kNow, false, "Web");
  web.writer = kWebWriter;
  const auto stored = store_pulled(device, {web});
  REQUIRE_FALSE(stored);
  CHECK(stored.error() == shared::Error::storage_full);
  CHECK(device.store.get_state().exercises == before);
}

namespace {

// Writes records into the device's journal as they are, as an older firmware would have (no newer-than check).
void append_as_is(Device& device, std::vector<Record> records, journal::AppendKind kind) {
  bool is_written = false;
  device.writer.append(std::move(records), kind, [&](shared::Result<std::vector<Record>> written) {
    REQUIRE(written);
    is_written = true;
  });
  device.scheduler.run_due();
  REQUIRE(is_written);
}

// The seed exercise as it was at seed revision 0: no steps.
Record make_revision_0(Record seed) {
  exercises::Exercise exercise = exercises::decode_exercise(seed).value();
  exercise.how.clear();
  seed.changed_at_ms = 0;
  seed.data = exercises::encode_exercise_data(exercise);
  const auto at = seed.data.find(",\"how\":\"\"");
  if (at != std::string::npos) seed.data.erase(at, 9);  // revision 0 had no how key at all
  return seed;
}

}  // namespace

TEST_CASE("training_store.seed_revision_1_beats_a_pulled_revision_0_at_start_up") {
  MemoryJournalFiles files;
  const Record seed = get_seed_exercise();
  REQUIRE(seed.changed_at_ms == 1);
  const Record old = make_revision_0(seed);
  REQUIRE(old.data.find("\"how\"") == std::string::npos);
  {
    Device before{files};
    append_as_is(before, {old}, journal::AppendKind::pulled);
  }
  // The next start: the built-in seeds, then the journal with revision 0 in it.
  Device device{files};
  CHECK(std::ranges::any_of(device.replayed, [&](const Record& r) { return r.id == seed.id && r.changed_at_ms == 0; }));
  const exercises::Exercise* exercise = nullptr;
  for (const auto& each : device.store.get_state().exercises) {
    if (each.id == seed.id) exercise = &each;
  }
  REQUIRE(exercise != nullptr);
  CHECK(exercise->how == exercises::decode_exercise(seed).value().how);
  CHECK_FALSE(exercise->how.empty());
}

TEST_CASE("training_store.an_own_edit_at_the_build_floor_beats_seed_revision_1") {
  MemoryJournalFiles files;
  const Record seed = get_seed_exercise();
  // The owner's edit before revision 1 existed: a real time (the build floor at least), no steps.
  Record edit = make_version(make_revision_0(seed), journal::kBuildFloorUnixMs, true, "Mine");
  {
    Device before{files};
    append_as_is(before, {edit}, journal::AppendKind::edit);
  }
  Device device{files};
  const exercises::Exercise* exercise = nullptr;
  for (const auto& each : device.store.get_state().exercises) {
    if (each.id == seed.id) exercise = &each;
  }
  REQUIRE(exercise != nullptr);
  CHECK(exercise->name == "Mine");
  CHECK(exercise->how.empty());  // the edit stays the owner's; the seed's steps do not overwrite it
}

// L2: sets in order of logged_at_ms, then id; replayed before the load and pulled after it alike.
TEST_CASE("training_store.fixture_order_cases") {
  using namespace live_fixture;
  const cJSON* item = nullptr;
  cJSON_ArrayForEach(item, get(get_fixture(), "order_cases")) {
    CAPTURE(get_text(item, "name"));
    for (const bool is_loaded_first : {false, true}) {
      CAPTURE(is_loaded_first);
      World world;
      if (is_loaded_first) world.finish();
      const cJSON* set = nullptr;
      cJSON_ArrayForEach(set, get(item, "sets")) {
        const std::string at = std::to_string(get_ms(set, "logged_at_ms"));
        world.store.apply(make_record(R"({"id":")" + get_text(set, "id") + R"(","kind":"set","changed_at_ms":)" + at +
                                      R"(,"data":{"session_id":")" + hex("5", 1) + R"(","exercise_id":")" + hex("e", 1) +
                                      R"(","set_no":1,"weight_g":0,"reps":1,"logged_at_ms":)" + at + "}}"));
      }
      const auto& state = is_loaded_first ? world.store.get_state() : world.finish();
      REQUIRE_FALSE(state.sets.empty());
      CHECK(state.sets.back().id.to_hex() == get_text(item, "last_id"));
    }
  }
}

TEST_CASE("training_store.newer_hidden_rest_change_replaces_it") {
  using namespace live_fixture;
  World world;
  world.finish();
  const std::string set_id = hex("5e", 1);
  const auto change = [&](int64_t changed_at_ms, bool hidden, const std::string& for_set) {
    return make_record(R"({"id":")" + hex("c", 1) + R"(","kind":"rest_change","changed_at_ms":)" +
                       std::to_string(changed_at_ms) + R"(,"hidden":)" + (hidden ? "true" : "false") +
                       R"(,"data":{"session_id":")" + hex("5", 1) + R"(","set_id":")" + for_set +
                       R"(","add_ms":60000}})");
  };
  world.store.apply(change(10, false, set_id));
  const auto& state = world.store.get_state();
  REQUIRE(state.find_rest_changes(make_record_id(set_id)).size() == 1);
  CHECK_FALSE(state.find_rest_changes(make_record_id(set_id)).front().is_hidden);
  world.store.apply(change(20, true, set_id));
  REQUIRE(state.find_rest_changes(make_record_id(set_id)).size() == 1);
  CHECK(state.find_rest_changes(make_record_id(set_id)).front().is_hidden);
  world.store.apply(change(15, false, set_id));  // older: kept out
  CHECK(state.find_rest_changes(make_record_id(set_id)).front().is_hidden);
  // A newer version naming another set moves it.
  world.store.apply(change(30, false, hex("5e", 2)));
  CHECK(state.find_rest_changes(make_record_id(set_id)).empty());
  CHECK(state.find_rest_changes(make_record_id(hex("5e", 2))).size() == 1);
  CHECK(state.find_rest_changes(make_record_id(hex("5e", 3))).empty());
}

TEST_CASE("training store: add_rest_change writes one own rest change with a new id") {
  MemoryJournalFiles files;
  Device device{files};
  REQUIRE(device.log({kNow, false}).has_value());
  const LoggedSet set = device.store.get_state().sets.back();
  std::optional<shared::Result<void>> answer;
  device.store.add_rest_change(set.session_id, set.id, 60'000, {kNow + 5'000, false},
                               [&](shared::Result<void> written) { answer = written; });
  device.scheduler.run_due();
  REQUIRE(answer.has_value());
  REQUIRE(answer->has_value());
  const auto changes = device.store.get_state().find_rest_changes(set.id);
  REQUIRE(changes.size() == 1);
  CHECK(changes.front().add_ms == 60'000);
  CHECK(changes.front().session_id == set.session_id);
  CHECK(changes.front().id != set.id);
  CHECK(changes.front().id != set.session_id);
  // Kept over a restart: replayed from the journal.
  Device again{files};
  CHECK(again.store.get_state().find_rest_changes(set.id).size() == 1);
  // One write at a time.
  again.store.add_rest_change(set.session_id, set.id, 60'000, {kNow + 6'000, false}, [](auto) {});
  std::optional<shared::Result<void>> busy;
  again.store.add_rest_change(set.session_id, set.id, 60'000, {kNow + 6'000, false},
                              [&](shared::Result<void> written) { busy = written; });
  REQUIRE(busy.has_value());
  CHECK(busy->error() == shared::Error::busy);
  again.scheduler.run_due();
  CHECK(again.store.get_state().find_rest_changes(set.id).size() == 2);
}
