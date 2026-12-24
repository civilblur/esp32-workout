#include "journal/service/inline_journal_writer.h"

#include <optional>
#include <utility>

namespace journal {

InlineJournalWriter::InlineJournalWriter(Journal& journal, shared::Scheduler& scheduler)
    : journal_(journal), scheduler_(scheduler) {}

void InlineJournalWriter::append(std::vector<Record> records, AppendKind kind,
                                 std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  cache_.set(get_values());
  cache_.begin_append();
  auto result = journal_.append(std::move(records), kind);
  cache_.finish_later(scheduler_, read_journal_values(journal_), std::move(on_done), std::move(result));
}

void InlineJournalWriter::read_outbox(uint64_t after_seq, size_t max_count,
                                      std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  cache_.set(get_values());
  cache_.begin_job();
  auto result = journal_.read_outbox(after_seq, max_count);
  cache_.finish_job_later(
      scheduler_, std::nullopt,
      [on_done = std::move(on_done), result = std::move(result)]() mutable { on_done(std::move(result)); });
}

void InlineJournalWriter::write_sync_marks(SyncMarks marks, std::function<void(shared::Result<void>)> on_done) {
  cache_.set(get_values());
  cache_.begin_job();
  const auto result = journal_.write_sync_marks(marks);
  cache_.finish_job_later(scheduler_, read_journal_values(journal_),
                          [on_done = std::move(on_done), result] { on_done(result); });
}

}  // namespace journal
