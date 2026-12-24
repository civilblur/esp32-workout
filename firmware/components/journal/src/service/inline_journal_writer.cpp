#include "journal/service/inline_journal_writer.h"

#include <utility>

namespace journal {

InlineJournalWriter::InlineJournalWriter(Journal& journal, shared::Scheduler& scheduler)
    : journal_(journal), scheduler_(scheduler) {}

void InlineJournalWriter::append(std::vector<Record> records, AppendKind kind,
                                 std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  ++pending_count_;
  auto result = journal_.append(std::move(records), kind);
  scheduler_.post_job([this, on_done = std::move(on_done), result = std::move(result)]() mutable {
    --pending_count_;
    on_done(std::move(result));
  });
}

}  // namespace journal
