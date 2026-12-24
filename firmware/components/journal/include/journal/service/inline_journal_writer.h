#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "journal/port/journal_writer.h"
#include "journal/service/journal.h"
#include "journal/service/writer_cache.h"
#include "shared/port/scheduler.h"

namespace journal {

// A JournalWriter that writes on the calling task (simulator, tests). Must outlive the jobs it posts.
class InlineJournalWriter final : public JournalWriter {
 public:
  InlineJournalWriter(Journal& journal, shared::Scheduler& scheduler);

  void append(std::vector<Record> records, AppendKind kind,
              std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  void read_outbox(uint64_t after_seq, size_t max_count,
                   std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  void write_sync_marks(SyncMarks marks, std::function<void(shared::Result<void>)> on_done) override;
  RecordId make_record_id() override { return journal_.make_record_id(); }
  WriterId get_writer() const override { return get_values().writer; }
  SyncMarks get_sync_marks() const override { return get_values().marks; }
  JournalStatus get_status() const override { return get_values().status; }
  uint64_t get_last_seq() const override { return get_values().last_seq; }
  int64_t get_newest_change_ms() const override { return get_values().newest_change_ms; }
  bool is_busy() const override { return cache_.is_busy(); }

 private:
  // One task, so the journal is read directly when idle; while an on_done is due, the values from before its job,
  // as the worker writer shows them.
  JournalValues get_values() const { return cache_.is_settled() ? read_journal_values(journal_) : cache_.get(); }

  Journal& journal_;
  shared::Scheduler& scheduler_;
  WriterCache cache_;
};

}  // namespace journal
