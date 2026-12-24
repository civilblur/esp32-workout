#include "journal/service/journal.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "journal/model/record_line.h"
#include "journal/model/sync_marks.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/writer_cache.h"

using demo::MemoryJournalFiles;
using journal::AppendKind;
using journal::Journal;
using journal::JournalState;
using journal::Record;
using journal::RecordId;
using journal::RecordKind;
using journal::SyncMarks;
using journal::WriterId;

namespace {

constexpr int64_t kTime = 1797872520000;  // 2026-12-21 UTC
const char* const kMonth = "2026-12.jl";

WriterId make_writer() { return RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value(); }

struct Opened {
  std::vector<Record> records;
  shared::Result<void> result;
};

Opened open(Journal& journal) {
  Opened opened;
  opened.result = journal.open(make_writer, [&](const Record& record) { opened.records.push_back(record); });
  return opened;
}

Record make_set(Journal& journal, int number, int64_t changed_at_ms = kTime) {
  Record record;
  record.id = journal.make_record_id();
  record.kind = RecordKind::set;
  record.changed_at_ms = changed_at_ms + number;
  record.data = R"({"set_no":)" + std::to_string(number) + "}";
  return record;
}

bool append_set(Journal& journal, int number) {
  return journal.append({make_set(journal, number)}, AppendKind::set).has_value();
}

std::string read_file(const MemoryJournalFiles& files, std::string_view name) {
  return files.read_file(name).value_or("<missing>");
}

std::vector<std::string> data_of(const std::vector<Record>& records) {
  std::vector<std::string> data;
  for (const Record& record : records) data.push_back(record.data);
  return data;
}

constexpr int64_t kNovember = 1795000000000;  // 2026-11-18 UTC
constexpr int64_t kOctober = 1792000000000;   // 2026-10-14 UTC
const char* const kDbId = "db0000000000000000000000000000d1";

std::vector<uint64_t> seqs_of(const shared::Result<std::vector<Record>>& records) {
  REQUIRE(records.has_value());
  std::vector<uint64_t> seqs;
  for (const Record& record : *records) seqs.push_back(record.seq);
  return seqs;
}

// Changes one byte of the month file's line with this set number.
void damage_line(MemoryJournalFiles& files, std::string_view name, int number) {
  std::string text = read_file(files, name);
  const size_t at = text.find(R"("set_no":)" + std::to_string(number) + "}");
  REQUIRE(at != std::string::npos);
  text[at + 1] ^= 1;
  REQUIRE(files.replace_file(name, text).has_value());
}

// A record as the server sends it: another writer, no sequence number.
Record make_pulled(int64_t changed_at_ms = kTime) {
  Record record;
  record.id = RecordId::parse_hex("aa000000000000000000000000000001").value();
  record.kind = RecordKind::set;
  record.changed_at_ms = changed_at_ms;
  record.writer = RecordId::parse_hex("e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5").value();
  record.data = R"({"set_no":9})";
  return record;
}

std::vector<std::string> sets(std::initializer_list<int> numbers) {
  std::vector<std::string> data;
  for (const int number : numbers) data.push_back(R"({"set_no":)" + std::to_string(number) + "}");
  return data;
}

}  // namespace

TEST_CASE("journal.new_journal_writes_meta") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  CHECK(journal.get_status().state == JournalState::unavailable);
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(opened.records.empty());
  CHECK(read_file(files, "meta.json") ==
        R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0,"db":"","since":0,"ids":0})");
  CHECK(journal.get_status().state == JournalState::ok);
  CHECK(journal.get_status().total_bytes > 0);
  CHECK(journal.get_writer() == make_writer());
  CHECK(journal.get_last_seq() == 0);
  CHECK(journal.get_acked_seq() == 0);
  CHECK(journal.get_newest_change_ms() == 0);
}

TEST_CASE("journal.append_assigns_seq_and_writer") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  const auto written = journal.append({make_set(journal, 1), make_set(journal, 2)}, AppendKind::set);
  REQUIRE(written.has_value());
  REQUIRE(written->size() == 2);
  CHECK(written->at(0).seq == 1);
  CHECK(written->at(1).seq == 2);
  CHECK(written->at(0).writer == make_writer());
  CHECK(written->at(0).kind_name == "set");
  CHECK(journal.get_last_seq() == 2);
  CHECK(journal.get_newest_change_ms() == kTime + 2);
  CHECK(read_file(files, kMonth) ==
        journal::encode_record_line(written->at(0)) + journal::encode_record_line(written->at(1)));
  CHECK(journal.get_status().used_bytes > static_cast<int64_t>(read_file(files, kMonth).size()));
}

TEST_CASE("journal.month_file_is_the_first_records_utc_month") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  Record last = make_set(journal, 1);
  last.changed_at_ms = 1798761599999;  // 2026-12-31T23:59:59.999Z
  Record next = make_set(journal, 2);
  next.changed_at_ms = 1798761600000;  // 2027-01-01T00:00:00Z
  REQUIRE(journal.append({last, next}, AppendKind::set).has_value());
  REQUIRE(journal.append({next}, AppendKind::edit).has_value());
  CHECK(files.list_files().value() == std::vector<std::string>{"2026-12.jl", "2027-01.jl", "meta.json"});
}

TEST_CASE("journal.reopen_replays_in_order") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    Record later = make_set(journal, 3);
    later.changed_at_ms = 1798761600000;  // the next month's file
    REQUIRE(journal.append({later}, AppendKind::set).has_value());
    REQUIRE(append_set(journal, 1));
    REQUIRE(append_set(journal, 2));
  }
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(data_of(opened.records) == sets({1, 2, 3}));
  CHECK(journal.get_last_seq() == 3);
  CHECK(journal.get_newest_change_ms() == 1798761600000);
  CHECK(journal.get_skipped_line_count() == 0);
}

TEST_CASE("journal.torn_tail_at_every_offset") {
  MemoryJournalFiles original;
  {
    Journal journal{original, false};
    REQUIRE(open(journal).result.has_value());
    for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
  }
  const std::string whole = read_file(original, kMonth);
  const size_t third = whole.rfind('\n', whole.size() - 2) + 1;
  for (size_t cut = third; cut < whole.size(); ++cut) {
    CAPTURE(cut);
    MemoryJournalFiles files = original;
    files.cut_file(kMonth, cut);
    Journal journal{files, false};
    const Opened opened = open(journal);
    REQUIRE(opened.result.has_value());
    CHECK(data_of(opened.records) == sets({1, 2}));
    CHECK(journal.get_skipped_line_count() == 0);
    CHECK(read_file(files, kMonth) == whole.substr(0, third));
    REQUIRE(append_set(journal, 3));
    Journal again{files, false};
    CHECK(data_of(open(again).records) == sets({1, 2, 3}));
    CHECK(again.get_skipped_line_count() == 0);
  }
}

TEST_CASE("journal.damaged_middle_line_is_skipped") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
  }
  std::string text = read_file(files, kMonth);
  text[text.find('\n') + 5] ^= 1;
  REQUIRE(files.replace_file(kMonth, text).has_value());
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(data_of(opened.records) == sets({1, 3}));
  CHECK(journal.get_skipped_line_count() == 1);
  CHECK(read_file(files, kMonth) == text);
}

TEST_CASE("journal.full_refuses_and_deletes_nothing") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));

  files.set_capacity(40 * 1024);  // above the set reserve, below the edit reserve
  const std::string before = read_file(files, kMonth);
  const auto edit = journal.append({make_set(journal, 2)}, AppendKind::edit);
  REQUIRE_FALSE(edit.has_value());
  CHECK(edit.error() == shared::Error::storage_full);
  CHECK(read_file(files, kMonth) == before);
  CHECK(journal.get_last_seq() == 1);
  REQUIRE(append_set(journal, 2));

  files.set_capacity(journal::kSetReserveBytes);
  const std::string full = read_file(files, kMonth);
  const auto set = journal.append({make_set(journal, 3)}, AppendKind::set);
  REQUIRE_FALSE(set.has_value());
  CHECK(set.error() == shared::Error::storage_full);
  CHECK(read_file(files, kMonth) == full);
  CHECK(journal.get_status().state == JournalState::ok);
  Journal again{files, false};
  CHECK(data_of(open(again).records) == sets({1, 2}));

  files.set_capacity(4 * 1024 * 1024);  // space is back
  CHECK(append_set(journal, 3));
}

TEST_CASE("journal.failed_write_keeps_seq") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  files.set_failing(true);
  const auto failed = journal.append({make_set(journal, 2)}, AppendKind::set);
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error() == shared::Error::storage_failed);
  CHECK(journal.get_last_seq() == 1);
  CHECK(journal.get_newest_change_ms() == kTime + 1);
}

TEST_CASE("journal.failed_write_cuts_its_bytes") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  const std::string before = read_file(files, kMonth);
  files.set_failing_after(20);
  const auto failed = journal.append({make_set(journal, 2)}, AppendKind::set);
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error() == shared::Error::storage_failed);
  CHECK(read_file(files, kMonth) == before);
  CHECK(journal.get_status().state == JournalState::ok);
  REQUIRE(append_set(journal, 3));
  Journal again{files, false};
  CHECK(data_of(open(again).records) == sets({1, 3}));
  CHECK(again.get_skipped_line_count() == 0);
}

TEST_CASE("journal.failed_first_write_of_a_month_is_cut") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  files.set_failing(true);  // the month file is never made
  CHECK_FALSE(append_set(journal, 1));
  files.set_failing(false);
  CHECK(journal.get_status().state == JournalState::ok);
  files.set_failing_after(20);
  CHECK_FALSE(append_set(journal, 1));
  CHECK(read_file(files, kMonth) == "");
  REQUIRE(append_set(journal, 2));
  Journal again{files, false};
  CHECK(data_of(open(again).records) == sets({2}));
  CHECK(again.get_skipped_line_count() == 0);
}

TEST_CASE("journal.failed_cut_turns_read_only") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  files.set_failing_after(20);
  files.set_truncate_failing(true);
  CHECK_FALSE(append_set(journal, 2));
  CHECK(journal.get_status().state == JournalState::read_only);
  const auto refused = journal.append({make_set(journal, 3)}, AppendKind::set);
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error() == shared::Error::unsupported);

  files.set_truncate_failing(false);
  Journal again{files, false};
  CHECK(data_of(open(again).records) == sets({1}));
  REQUIRE(append_set(again, 2));
  Journal third{files, false};
  CHECK(data_of(open(third).records) == sets({1, 2}));
  CHECK(third.get_skipped_line_count() == 0);
}

TEST_CASE("journal.uncut_torn_tail_at_open_is_never_appended_to") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    REQUIRE(append_set(journal, 1));
    REQUIRE(append_set(journal, 2));
  }
  files.cut_file(kMonth, read_file(files, kMonth).size() - 3);
  files.set_truncate_failing(true);
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(data_of(opened.records) == sets({1}));
  CHECK(journal.get_status().state == JournalState::read_only);
  CHECK_FALSE(append_set(journal, 3));
}

TEST_CASE("journal.a_record_that_would_not_read_back_is_refused") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  for (const char* data : {"", "[]", "{", "{}\n", "{\n}"}) {
    CAPTURE(data);
    Record record = make_set(journal, 1);
    record.data = data;
    const auto refused = journal.append({make_set(journal, 2), record}, AppendKind::set);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == shared::Error::input_invalid);
  }
  Record unnamed = make_set(journal, 1);
  unnamed.kind = RecordKind::other;
  CHECK(journal.append({unnamed}, AppendKind::set).error() == shared::Error::input_invalid);
  Record negative = make_set(journal, 1);
  negative.changed_at_ms = -1;
  CHECK(journal.append({negative}, AppendKind::set).error() == shared::Error::input_invalid);
  CHECK(files.list_files().value() == std::vector<std::string>{"meta.json"});
  CHECK(journal.get_last_seq() == 0);
}

TEST_CASE("journal.other_files_are_ignored") {
  MemoryJournalFiles files;
  REQUIRE(files.replace_file("meta.json.tmp", "half a meta").has_value());
  REQUIRE(files.replace_file("notes.txt", "stray").has_value());
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(opened.records.empty());
  CHECK(journal.get_writer() == make_writer());
  CHECK(journal.get_skipped_line_count() == 0);
  CHECK(read_file(files, "meta.json.tmp") == "half a meta");
  CHECK(read_file(files, "notes.txt") == "stray");
}

TEST_CASE("journal.unreadable_is_unavailable") {
  MemoryJournalFiles files;
  files.set_unreadable(true);
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE_FALSE(opened.result.has_value());
  CHECK(opened.result.error() == shared::Error::storage_failed);
  CHECK(journal.get_status().state == JournalState::unavailable);
  CHECK(journal.append({make_set(journal, 1)}, AppendKind::set).error() == shared::Error::unsupported);
}

TEST_CASE("journal.read_only_never_writes") {
  MemoryJournalFiles empty;
  Journal fresh{empty, true};
  REQUIRE(open(fresh).result.has_value());
  CHECK(fresh.get_status().state == JournalState::read_only);
  CHECK(empty.list_files().value().empty());

  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    REQUIRE(append_set(journal, 1));
    REQUIRE(append_set(journal, 2));
  }
  files.cut_file(kMonth, read_file(files, kMonth).size() - 3);
  const std::string torn = read_file(files, kMonth);
  Journal journal{files, true};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(data_of(opened.records) == sets({1}));
  CHECK(read_file(files, kMonth) == torn);
  CHECK(journal.append({make_set(journal, 3)}, AppendKind::set).error() == shared::Error::unsupported);
  CHECK(read_file(files, kMonth) == torn);
}

TEST_CASE("journal.newer_meta_is_read_only") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    REQUIRE(append_set(journal, 1));
  }
  const std::string meta = R"({"v":2,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0,"new":true})";
  REQUIRE(files.replace_file("meta.json", meta).has_value());
  Journal journal{files, false};
  const Opened opened = open(journal);
  REQUIRE(opened.result.has_value());
  CHECK(data_of(opened.records) == sets({1}));
  CHECK(journal.get_status().state == JournalState::read_only);
  CHECK_FALSE(append_set(journal, 2));
  CHECK(read_file(files, "meta.json") == meta);
}

TEST_CASE("journal.ack_is_read_and_seq_never_goes_back") {
  MemoryJournalFiles files;
  REQUIRE(files.replace_file("meta.json", R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":7})"));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_acked_seq() == 7);
  CHECK(journal.get_last_seq() == 7);
}

TEST_CASE("journal.missing_meta_takes_newest_writer") {
  MemoryJournalFiles files;
  Record older;
  older.id = RecordId::parse_hex("aaaaaaaaaaaaaaaa0000000000000009").value();
  older.kind = RecordKind::set;
  older.kind_name = "set";
  older.writer = RecordId::parse_hex("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa").value();
  older.changed_at_ms = kTime;
  older.seq = 9;
  Record newer = older;
  newer.id = RecordId::parse_hex("bbbbbbbbbbbbbbbb0000000000000004").value();
  newer.writer = RecordId::parse_hex("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb").value();
  newer.changed_at_ms = kTime + 1;
  newer.seq = 3;
  REQUIRE(files.append_and_sync(kMonth, journal::encode_record_line(newer) + journal::encode_record_line(older)));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_writer() == newer.writer);
  CHECK(journal.get_last_seq() == 3);
  CHECK(journal.get_acked_seq() == 0);
  CHECK(journal.make_record_id().to_hex() == "bbbbbbbbbbbbbbbb0000000000000005");
  CHECK(read_file(files, "meta.json") ==
        R"({"v":1,"writer":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","ack":0,"db":"","since":0,"ids":4})");
}

TEST_CASE("journal.record_ids_continue_after_reopen") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000001");
    REQUIRE(append_set(journal, 1));  // takes counter 2
    REQUIRE(append_set(journal, 2));  // takes counter 3
    Record foreign = make_set(journal, 3);
    foreign.id = RecordId::parse_hex("eeeeeeeeeeeeeeee00000000000000ff").value();
    REQUIRE(journal.append({foreign}, AppendKind::edit).has_value());
  }
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000004");
  CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000005");
}

TEST_CASE("journal.inline_writer_is_busy_until_its_job_runs") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  CHECK_FALSE(writer.is_busy());
  Record record = make_set(journal, 1);
  record.id = writer.make_record_id();
  int done = 0;
  writer.append({record}, AppendKind::set, [&](shared::Result<std::vector<Record>> result) {
    ++done;
    CHECK_FALSE(writer.is_busy());
    REQUIRE(result.has_value());
    CHECK(result->at(0).seq == 1);
  });
  CHECK(writer.is_busy());
  CHECK(done == 0);
  CHECK(read_file(files, kMonth) != "<missing>");  // written at once
  scheduler.run_due();
  CHECK(done == 1);
  CHECK_FALSE(writer.is_busy());
  CHECK(writer.get_status().state == JournalState::ok);
}

TEST_CASE("journal.writer_values_change_only_when_the_job_runs") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  FakeScheduler scheduler;
  journal::InlineJournalWriter writer{journal, scheduler};
  CHECK(writer.get_status().state == JournalState::unavailable);
  REQUIRE(open(journal).result.has_value());
  CHECK(writer.get_status().state == JournalState::ok);
  CHECK(writer.get_last_seq() == 0);

  Record record = make_set(journal, 1);
  record.id = writer.make_record_id();
  const int64_t used_before = writer.get_status().used_bytes;
  writer.append({record}, AppendKind::set, [&](shared::Result<std::vector<Record>>) {
    CHECK(writer.get_last_seq() == 1);  // already the new values in on_done
  });
  CHECK(writer.get_last_seq() == 0);
  CHECK(writer.get_newest_change_ms() == 0);
  CHECK(writer.get_status().used_bytes == used_before);
  scheduler.run_due();
  CHECK(writer.get_last_seq() == 1);
  CHECK(writer.get_newest_change_ms() == record.changed_at_ms);
  CHECK(writer.get_status().used_bytes > used_before);
}

TEST_CASE("journal.writer_cache_keeps_newer_values_over_a_refused_append") {
  FakeScheduler scheduler;
  journal::WriterCache cache;
  CHECK(cache.get().status.state == JournalState::unavailable);
  const auto ignore = [](shared::Result<std::vector<Record>>) {};
  cache.begin_append();
  cache.begin_append();
  // The first append's result, then a second one that never reached the journal.
  journal::JournalValues written;
  written.status.state = JournalState::ok;
  written.last_seq = 4;
  written.newest_change_ms = 9;
  cache.finish_later(scheduler, written, ignore, std::vector<Record>{});
  cache.finish_later(scheduler, std::nullopt, ignore, std::unexpected(shared::Error::busy));
  CHECK(cache.get().last_seq == 0);
  CHECK(cache.is_busy());
  scheduler.run_due();
  CHECK(cache.get().last_seq == 4);
  CHECK(cache.get().newest_change_ms == 9);
  CHECK(cache.get().status.state == JournalState::ok);
  CHECK_FALSE(cache.is_busy());
}

// esp_littlefs_info walks the file system: an append asks once, for the reserve check and the status.
TEST_CASE("journal.one_usage_read_per_append") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  const int32_t after_open = files.get_usage_read_count();
  CHECK(after_open == 1);
  REQUIRE(append_set(journal, 1));
  CHECK(files.get_usage_read_count() == after_open + 1);
  // The status still counts the appended bytes.
  CHECK(journal.get_status().used_bytes == files.get_usage()->total_bytes - files.get_usage()->free_bytes);
  CHECK(journal.get_status().total_bytes == 4 * 1024 * 1024);
}

TEST_CASE("journal.sync_marks_round_trip") {
  MemoryJournalFiles files;
  const SyncMarks marks{2, kDbId, 25};
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    CHECK(journal.get_sync_marks() == SyncMarks{});
    for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
    REQUIRE(journal.write_sync_marks(marks).has_value());
    CHECK(journal.get_sync_marks() == marks);
    CHECK(journal.get_acked_seq() == 2);
  }
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_sync_marks() == marks);
  CHECK(journal.get_last_seq() == 3);
  const std::string meta = read_file(files, "meta.json");
  CHECK(meta.find(R"("db":"db0000000000000000000000000000d1")") != std::string::npos);
  CHECK(meta.find(R"("since":25)") != std::string::npos);
  CHECK(meta.find(R"("ids":3)") != std::string::npos);
}

TEST_CASE("journal.marks_refuse_an_ack_past_the_last_seq") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
  const std::string meta = read_file(files, "meta.json");
  for (const SyncMarks& marks : {SyncMarks{4, kDbId, 0}, SyncMarks{1, kDbId, -1}, SyncMarks{1, "XYZ", 0},
                                 SyncMarks{1, std::string(65, 'a'), 0}}) {
    const auto refused = journal.write_sync_marks(marks);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == shared::Error::input_invalid);
  }
  CHECK(read_file(files, "meta.json") == meta);
  CHECK(journal.get_sync_marks() == SyncMarks{});
}

TEST_CASE("journal.failed_marks_write_keeps_the_old_marks") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  files.set_failing(true);
  const auto failed = journal.write_sync_marks({1, kDbId, 5});
  REQUIRE_FALSE(failed.has_value());
  CHECK(failed.error() == shared::Error::storage_failed);
  CHECK(journal.get_sync_marks() == SyncMarks{});
}

TEST_CASE("journal.marks_on_a_read_only_journal_are_unsupported") {
  MemoryJournalFiles files;
  Journal journal{files, true};
  REQUIRE(open(journal).result.has_value());
  const auto refused = journal.write_sync_marks({0, kDbId, 1});
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error() == shared::Error::unsupported);
  CHECK(files.list_files().value().empty());
}

TEST_CASE("journal.meta_from_plan_3b_reads_as_no_server") {
  MemoryJournalFiles files;
  REQUIRE(files.replace_file("meta.json", R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0})"));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_sync_marks() == SyncMarks{0, "", 0});
  CHECK(journal.get_status().state == JournalState::ok);
}

TEST_CASE("journal.bad_db_id_reads_as_empty") {
  MemoryJournalFiles files;
  REQUIRE(files.replace_file("meta.json",
                             R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0,"db":"XYZ","since":-3})"));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_sync_marks() == SyncMarks{0, "", 0});
}

TEST_CASE("journal.id_counter_survives_a_damaged_last_line") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
    REQUIRE(journal.write_sync_marks({0, kDbId, 0}).has_value());
  }
  damage_line(files, kMonth, 3);
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.get_skipped_line_count() == 1);
  CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000004");
}

TEST_CASE("journal.next_seq_after_a_failed_append") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  files.set_failing_after(10);
  CHECK_FALSE(append_set(journal, 2));
  const auto written = journal.append({make_set(journal, 3)}, AppendKind::set);
  REQUIRE(written.has_value());
  CHECK(written->front().seq == 2);
}

TEST_CASE("journal.outbox_is_own_records_in_seq_order") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  REQUIRE(journal.append({make_set(journal, 2, kNovember)}, AppendKind::set).has_value());
  REQUIRE(append_set(journal, 3));
  REQUIRE(read_file(files, "2026-11.jl") != "<missing>");
  Journal again{files, false};
  REQUIRE(open(again).result.has_value());
  for (const Journal* each : {&journal, &again}) {
    CHECK(seqs_of(each->read_outbox(0, 50)) == std::vector<uint64_t>{1, 2, 3});
    CHECK(seqs_of(each->read_outbox(1, 1)) == std::vector<uint64_t>{2});
    CHECK(seqs_of(each->read_outbox(3, 50)).empty());
    CHECK(seqs_of(each->read_outbox(0, 0)).empty());
  }
}

TEST_CASE("journal.outbox_skips_a_damaged_line") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  for (int number = 1; number <= 3; ++number) REQUIRE(append_set(journal, number));
  damage_line(files, kMonth, 2);
  CHECK(seqs_of(journal.read_outbox(0, 50)) == std::vector<uint64_t>{1, 3});
}

TEST_CASE("journal.outbox_fails_on_an_unreadable_file") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(journal.append({make_set(journal, 1, kNovember)}, AppendKind::set).has_value());
  REQUIRE(append_set(journal, 2));
  files.set_unreadable(true);
  const auto outbox = journal.read_outbox(0, 50);
  REQUIRE_FALSE(outbox.has_value());
  CHECK(outbox.error() == shared::Error::storage_failed);
}

TEST_CASE("journal.outbox_of_an_unavailable_journal_is_unsupported") {
  MemoryJournalFiles files;
  files.set_unreadable(true);
  Journal journal{files, false};
  REQUIRE_FALSE(open(journal).result.has_value());
  CHECK(journal.read_outbox(0, 50).error() == shared::Error::unsupported);
}

TEST_CASE("journal.outbox_reads_only_the_files_it_needs") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  int number = 0;
  for (const int64_t month : {kOctober, kNovember, kTime}) {
    for (int i = 0; i < 10; ++i) {
      ++number;
      REQUIRE(journal.append({make_set(journal, number, month)}, AppendKind::set).has_value());
    }
  }
  const int32_t before = files.get_read_count();
  CHECK(seqs_of(journal.read_outbox(20, 5)) == std::vector<uint64_t>{21, 22, 23, 24, 25});
  CHECK(files.get_read_count() == before + 1);
  // A full batch from the first month leaves the later ones unread.
  CHECK(seqs_of(journal.read_outbox(0, 5)) == std::vector<uint64_t>{1, 2, 3, 4, 5});
  CHECK(files.get_read_count() == before + 2);
}

TEST_CASE("journal.pulled_records_leave_the_time_floor") {
  constexpr int64_t kNextYear = kTime + 365LL * 24 * 3600 * 1000;
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  REQUIRE(journal.append({make_pulled(kNextYear)}, AppendKind::pulled).has_value());
  CHECK(journal.get_newest_change_ms() == kTime + 1);
  Journal again{files, false};
  CHECK(open(again).records.size() == 2);
  CHECK(again.get_newest_change_ms() == kTime + 1);
}

TEST_CASE("journal.pulled_append_keeps_writer_and_no_seq") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  const std::string before = read_file(files, kMonth);
  const Record pulled = make_pulled();
  const auto written = journal.append({pulled}, AppendKind::pulled);
  REQUIRE(written.has_value());
  CHECK(written->front().writer == pulled.writer);
  CHECK(written->front().seq == 0);
  const std::string line = read_file(files, kMonth).substr(before.size());
  CHECK(line.find(R"("writer":"e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5")") != std::string::npos);
  CHECK(line.find(R"("seq")") == std::string::npos);
  CHECK(journal.get_last_seq() == 1);
  CHECK(seqs_of(journal.read_outbox(0, 50)) == std::vector<uint64_t>{1});

  Journal again{files, false};
  const Opened opened = open(again);
  REQUIRE(opened.records.size() == 2);
  CHECK(opened.records.back().writer == pulled.writer);
  CHECK(opened.records.back().seq == 0);
  CHECK(again.get_writer() == make_writer());
  CHECK(again.get_last_seq() == 1);

  Record numbered = make_pulled();
  numbered.seq = 5;
  const auto refused = again.append({numbered}, AppendKind::pulled);
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error() == shared::Error::input_invalid);

  files.set_capacity(40 * 1024);  // above the set reserve, below the edit reserve
  const std::string full = read_file(files, kMonth);
  const auto no_room = again.append({make_pulled()}, AppendKind::pulled);
  REQUIRE_FALSE(no_room.has_value());
  CHECK(no_room.error() == shared::Error::storage_full);
  CHECK(read_file(files, kMonth) == full);
}

TEST_CASE("journal.pulled_record_with_an_id_never_issued_is_refused") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));  // takes counter 1
  const std::string before = read_file(files, kMonth);
  for (const char* id : {"d1d1d1d1d1d1d1d18000000000000000", "d1d1d1d1d1d1d1d10000000000000002"}) {
    CAPTURE(id);
    Record pulled = make_pulled();
    pulled.id = RecordId::parse_hex(id).value();
    const auto refused = journal.append({pulled}, AppendKind::pulled);
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == shared::Error::input_invalid);
  }
  CHECK(read_file(files, kMonth) == before);
  Journal again{files, false};
  REQUIRE(open(again).result.has_value());
  CHECK(again.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000002");
}

TEST_CASE("journal.pulled_edit_of_an_own_record_is_taken") {  // a web edit keeps the id the device made
  MemoryJournalFiles files;
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  REQUIRE(append_set(journal, 1));
  Record edit = make_pulled(kTime + 100);
  edit.id = RecordId::parse_hex("d1d1d1d1d1d1d1d10000000000000001").value();
  CHECK(journal.append({edit}, AppendKind::pulled).has_value());
}

TEST_CASE("journal.pulled_lines_never_raise_the_id_counter") {
  MemoryJournalFiles files;
  {
    Journal journal{files, false};
    REQUIRE(open(journal).result.has_value());
    REQUIRE(append_set(journal, 1));
  }
  Record poisoned = make_pulled();
  poisoned.id = RecordId::parse_hex("d1d1d1d1d1d1d1d18000000000000000").value();
  REQUIRE(files.append_and_sync(kMonth, journal::encode_record_line(poisoned)));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10000000000000002");
}

TEST_CASE("journal.record_ids_stop_at_the_max_instead_of_wrapping") {
  MemoryJournalFiles files;
  // One below 2^53, the largest count meta.json holds exactly.
  REQUIRE(files.replace_file("meta.json",
                             R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0,"ids":9007199254740991})"));
  Journal journal{files, false};
  REQUIRE(open(journal).result.has_value());
  CHECK(journal.make_record_id().to_hex() == "d1d1d1d1d1d1d1d10020000000000000");
  for (int i = 0; i < 2; ++i) CHECK(journal.make_record_id() == RecordId{});
  const auto refused = journal.append({make_set(journal, 1)}, AppendKind::set);
  REQUIRE_FALSE(refused.has_value());
  CHECK(refused.error() == shared::Error::input_invalid);
  CHECK(files.list_files().value() == std::vector<std::string>{"meta.json"});
  CHECK(journal.get_last_seq() == 0);
}
