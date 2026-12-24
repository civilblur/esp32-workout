#include "journal/service/inline_journal_writer.h"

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

}  // namespace journal
