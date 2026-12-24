#pragma once
// The device's JournalWriter: a flash write takes too long for the main loop (it holds the LVGL lock), so appends run
// on a task of their own. Device only.
#include <functional>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "journal/port/journal_writer.h"
#include "journal/service/journal.h"
#include "shared/port/scheduler.h"

namespace journal {

// Every call is from the main loop. Must outlive the jobs it posts: the app never frees it.
class WorkerJournalWriter final : public JournalWriter {
 public:
  WorkerJournalWriter(Journal& journal, shared::Scheduler& main_loop);
  WorkerJournalWriter(const WorkerJournalWriter&) = delete;
  WorkerJournalWriter& operator=(const WorkerJournalWriter&) = delete;

  // busy (through on_done) when 8 appends are already waiting.
  void append(std::vector<Record> records, AppendKind kind,
              std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  RecordId make_record_id() override { return journal_.make_record_id(); }
  // The status as of the last finished append or refresh_status; unavailable before either.
  JournalStatus get_status() const override { return status_; }
  bool is_busy() const override { return pending_count_ > 0; }

  // Reads the journal's status into the cache. Only while no append is queued: after the journal is opened.
  void refresh_status() { status_ = journal_.get_status(); }

 private:
  struct PendingAppend {
    std::vector<Record> records;
    AppendKind kind;
    std::function<void(shared::Result<std::vector<Record>>)> on_done;
  };

  static void run_task(void* writer);
  void run_appends();
  void finish_later(std::function<void(shared::Result<std::vector<Record>>)> on_done,
                    shared::Result<std::vector<Record>> result, JournalStatus status);

  Journal& journal_;
  shared::Scheduler& main_loop_;
  QueueHandle_t queue_ = nullptr;  // PendingAppend*, owned by the queue
  JournalStatus status_;           // the main loop's
  int pending_count_ = 0;          // the main loop's
};

}  // namespace journal
