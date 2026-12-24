#include "journal/service/inline_journal_writer.h"

#include <doctest/doctest.h>

#include <optional>
#include <vector>

#include "demo/memory_journal_files.h"
#include "fakes/fake_scheduler.h"
#include "journal/service/journal.h"

using demo::MemoryJournalFiles;
using journal::AppendKind;
using journal::InlineJournalWriter;
using journal::Journal;
using journal::Record;
using journal::RecordId;
using journal::SyncMarks;
using journal::WriterId;

namespace {

const char* const kDbId = "db0000000000000000000000000000d1";

WriterId make_writer() { return RecordId::parse_hex("d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1").value(); }

void open(Journal& journal) { REQUIRE(journal.open(make_writer, [](const Record&) {}).has_value()); }

Record make_set(InlineJournalWriter& writer) {
  Record record;
  record.id = writer.make_record_id();
  record.kind = journal::RecordKind::set;
  record.changed_at_ms = 1797872520000;
  record.data = R"({"set_no":1})";
  return record;
}

}  // namespace

TEST_CASE("inline_writer.sync_jobs_answer_later_and_in_order") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  open(journal);
  FakeScheduler scheduler;
  InlineJournalWriter writer{journal, scheduler};
  const Record record = make_set(writer);
  std::vector<int> answered;
  std::optional<shared::Result<std::vector<Record>>> outbox;
  writer.append({record}, AppendKind::set, [&](shared::Result<std::vector<Record>>) { answered.push_back(1); });
  writer.read_outbox(0, 50, [&](shared::Result<std::vector<Record>> result) {
    answered.push_back(2);
    outbox = std::move(result);
  });
  CHECK(answered.empty());
  scheduler.run_due();
  CHECK(answered == std::vector<int>{1, 2});
  REQUIRE(outbox.has_value());
  REQUIRE(outbox->has_value());
  REQUIRE((*outbox)->size() == 1);
  CHECK((*outbox)->at(0).id == record.id);
}

TEST_CASE("inline_writer.sync_jobs_do_not_make_it_busy") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  open(journal);
  FakeScheduler scheduler;
  InlineJournalWriter writer{journal, scheduler};
  int answers = 0;
  writer.write_sync_marks({0, kDbId, 5}, [&](shared::Result<void>) { ++answers; });
  writer.read_outbox(0, 50, [&](shared::Result<std::vector<Record>>) { ++answers; });
  CHECK_FALSE(writer.is_busy());
  scheduler.run_due();
  CHECK(answers == 2);
}

TEST_CASE("inline_writer.marks_cache_moves_in_the_job") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  open(journal);
  FakeScheduler scheduler;
  InlineJournalWriter writer{journal, scheduler};
  const SyncMarks marks{0, kDbId, 5};
  bool is_answered = false;
  writer.write_sync_marks(marks, [&](shared::Result<void> result) {
    is_answered = true;
    CHECK(result.has_value());
    CHECK(writer.get_sync_marks() == marks);
  });
  CHECK(writer.get_sync_marks() == SyncMarks{});
  scheduler.run_due();
  CHECK(is_answered);
  CHECK(writer.get_sync_marks() == marks);
}

TEST_CASE("inline_writer.get_writer_is_the_journals") {
  MemoryJournalFiles files;
  Journal journal{files, false};
  open(journal);
  FakeScheduler scheduler;
  InlineJournalWriter writer{journal, scheduler};
  CHECK(writer.get_writer() == make_writer());
}

TEST_CASE("inline_writer.marks_error_is_delivered") {
  MemoryJournalFiles files;
  const SyncMarks kept{0, kDbId, 3};
  {
    Journal journal{files, false};
    open(journal);
    REQUIRE(journal.write_sync_marks(kept).has_value());
  }
  Journal journal{files, true};
  open(journal);
  FakeScheduler scheduler;
  InlineJournalWriter writer{journal, scheduler};
  std::optional<shared::Result<void>> answer;
  writer.write_sync_marks({0, kDbId, 9}, [&](shared::Result<void> result) { answer = result; });
  scheduler.run_due();
  REQUIRE(answer.has_value());
  REQUIRE_FALSE(answer->has_value());
  CHECK(answer->error() == shared::Error::unsupported);
  CHECK(writer.get_sync_marks() == kept);
}
