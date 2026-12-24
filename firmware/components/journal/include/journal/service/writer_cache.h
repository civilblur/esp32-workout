#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "journal/model/record.h"
#include "journal/model/sync_marks.h"
#include "journal/service/journal.h"
#include "shared/model/error.h"
#include "shared/port/scheduler.h"

namespace journal {

// The values of a journal that the main loop reads.
struct JournalValues {
  JournalStatus status;
  uint64_t last_seq = 0;
  int64_t newest_change_ms = 0;
  WriterId writer;
  SyncMarks marks;
};

// Only on the task that may call the journal's getters then (journal.h).
JournalValues read_journal_values(const Journal& journal);

// A writer's main-loop copy of those values, changed only by a main-loop job, and the counts of appends and of other
// jobs (sync's) whose on_done has not run. Everything but finish_later and finish_job_later is the main loop's. Must
// outlive the jobs it posts.
class WriterCache {
 public:
  const JournalValues& get() const { return values_; }
  bool is_busy() const { return pending_count_ > 0; }  // appends only: LOG waits for these
  bool is_settled() const { return pending_count_ == 0 && job_count_ == 0; }

  // Only while nothing is queued.
  void set(const JournalValues& values) { values_ = values; }
  void begin_append() { ++pending_count_; }
  void begin_job() { ++job_count_; }

  // Any task: posts the job that ends one append. It takes `values`, then runs on_done. No values for an append that
  // never reached the journal: the ones an earlier append brought stay.
  void finish_later(shared::Scheduler& main_loop, std::optional<JournalValues> values,
                    std::function<void(shared::Result<std::vector<Record>>)> on_done,
                    shared::Result<std::vector<Record>> result);

  // finish_later for a job that is no append: it takes `values`, then runs deliver.
  void finish_job_later(shared::Scheduler& main_loop, std::optional<JournalValues> values,
                        std::function<void()> deliver);

 private:
  JournalValues values_;
  int pending_count_ = 0;
  int job_count_ = 0;
};

}  // namespace journal
