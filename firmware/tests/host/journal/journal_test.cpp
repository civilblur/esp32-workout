#include "journal/service/journal.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "journal/model/record_line.h"
#include "journal/service/inline_journal_writer.h"
#include "journal/service/writer_cache.h"

using demo::MemoryJournalFiles;
using journal::AppendKind;
using journal::Journal;
using journal::JournalState;
using journal::Record;
using journal::RecordId;
using journal::RecordKind;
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
  CHECK(read_file(files, "meta.json") == R"({"v":1,"writer":"d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1","ack":0})");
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
  CHECK(read_file(files, "meta.json") == R"({"v":1,"writer":"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","ack":0})");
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
