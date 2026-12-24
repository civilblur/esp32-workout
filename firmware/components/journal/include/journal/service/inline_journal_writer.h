#pragma once

#include <functional>
#include <vector>

#include "journal/port/journal_writer.h"
#include "journal/service/journal.h"
#include "shared/port/scheduler.h"

namespace journal {

// A JournalWriter that writes on the calling task (simulator, tests). Must outlive the jobs it posts.
class InlineJournalWriter final : public JournalWriter {
 public:
  InlineJournalWriter(Journal& journal, shared::Scheduler& scheduler);

  void append(std::vector<Record> records, AppendKind kind,
              std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  RecordId make_record_id() override { return journal_.make_record_id(); }
  JournalStatus get_status() const override { return journal_.get_status(); }
  bool is_busy() const override { return pending_count_ > 0; }

 private:
  Journal& journal_;
  shared::Scheduler& scheduler_;
  int pending_count_ = 0;
};

}  // namespace journal
