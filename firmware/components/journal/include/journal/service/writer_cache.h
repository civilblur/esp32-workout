#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "journal/model/record.h"
#include "journal/service/journal.h"
#include "shared/model/error.h"
#include "shared/port/scheduler.h"

namespace journal {

// The values of a journal that an append changes.
struct JournalValues {
  JournalStatus status;
  uint64_t last_seq = 0;
  int64_t newest_change_ms = 0;
};

// Only on the task that may call the journal's getters then (journal.h).
JournalValues read_journal_values(const Journal& journal);

// A writer's main-loop copy of those values, changed only by a main-loop job, and the count of appends whose on_done
// has not run. Everything but finish_later is the main loop's. Must outlive the jobs it posts.
class WriterCache {
 public:
  const JournalValues& get() const { return values_; }
  bool is_busy() const { return pending_count_ > 0; }

  // Only while no append is queued.
  void set(const JournalValues& values) { values_ = values; }
  void begin_append() { ++pending_count_; }

  // Any task: posts the job that ends one append. It takes `values`, then runs on_done. No values for an append that
  // never reached the journal: the ones an earlier append brought stay.
  void finish_later(shared::Scheduler& main_loop, std::optional<JournalValues> values,
                    std::function<void(shared::Result<std::vector<Record>>)> on_done,
                    shared::Result<std::vector<Record>> result);

 private:
  JournalValues values_;
  int pending_count_ = 0;
};

}  // namespace journal
