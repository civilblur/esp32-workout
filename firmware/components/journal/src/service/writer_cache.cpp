#include "journal/service/writer_cache.h"

#include <utility>

namespace journal {

JournalValues read_journal_values(const Journal& journal) {
  return {.status = journal.get_status(),
          .last_seq = journal.get_last_seq(),
          .newest_change_ms = journal.get_newest_change_ms(),
          .writer = journal.get_writer(),
          .marks = journal.get_sync_marks()};
}

void WriterCache::finish_later(shared::Scheduler& main_loop, std::optional<JournalValues> values,
                               std::function<void(shared::Result<std::vector<Record>>)> on_done,
                               shared::Result<std::vector<Record>> result) {
  main_loop.post_job([this, values, on_done = std::move(on_done), result = std::move(result)]() mutable {
    if (values) values_ = *values;
    --pending_count_;
    on_done(std::move(result));
  });
}

void WriterCache::finish_job_later(shared::Scheduler& main_loop, std::optional<JournalValues> values,
                                   std::function<void()> deliver) {
  main_loop.post_job([this, values = std::move(values), deliver = std::move(deliver)] {
    if (values) values_ = *values;
    --job_count_;
    deliver();
  });
}

}  // namespace journal
