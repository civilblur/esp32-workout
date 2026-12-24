#pragma once
// The device's JournalWriter: a flash write takes too long for the main loop (it holds the LVGL lock), so appends and
// sync's jobs run on a task of their own, one queue. Device only.
//
// Once this writer exists, the main loop never calls Journal's getters: that task writes what they read. It uses this
// writer's cached values (get_status, get_sync_marks and the like), which change only in the job that runs an
// on_done, and at refresh_status after the open.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "journal/port/journal_writer.h"
#include "journal/service/journal.h"
#include "journal/service/writer_cache.h"
#include "shared/port/scheduler.h"

namespace journal {

// Every call is from the main loop. Must outlive the jobs it posts: the app never frees it.
class WorkerJournalWriter final : public JournalWriter {
 public:
  static constexpr uint32_t kTaskStackBytes = 8 * 1024;  // internal RAM (xTaskCreate): a task that writes flash

  WorkerJournalWriter(Journal& journal, shared::Scheduler& main_loop);
  WorkerJournalWriter(const WorkerJournalWriter&) = delete;
  WorkerJournalWriter& operator=(const WorkerJournalWriter&) = delete;

  // Each of the three: busy (through on_done) when 8 jobs are already waiting.
  void append(std::vector<Record> records, AppendKind kind,
              std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  void read_outbox(uint64_t after_seq, size_t max_count,
                   std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  void write_sync_marks(SyncMarks marks, std::function<void(shared::Result<void>)> on_done) override;
  RecordId make_record_id() override { return journal_.make_record_id(); }
  // As of the last finished job or refresh_status; before either: unavailable, zeros and empty.
  JournalStatus get_status() const override { return cache_.get().status; }
  uint64_t get_last_seq() const override { return cache_.get().last_seq; }
  int64_t get_newest_change_ms() const override { return cache_.get().newest_change_ms; }
  WriterId get_writer() const override { return cache_.get().writer; }
  SyncMarks get_sync_marks() const override { return cache_.get().marks; }
  bool is_busy() const override { return cache_.is_busy(); }

  // The least free stack its task has had so far; 0 when the task was not created.
  uint32_t get_unused_stack_bytes() const { return task_ != nullptr ? uxTaskGetStackHighWaterMark(task_) : 0; }

  // Reads the journal's values into the cache. Only while nothing is queued: after the journal is opened.
  void refresh_status() { cache_.set(read_journal_values(journal_)); }

 private:
  struct PendingJob {
    std::function<void()> run;  // on the journal task
  };

  static void run_task(void* writer);
  void run_jobs();
  // Why a job can't be queued now; nothing: enqueue will take it (only the main loop fills the queue).
  std::optional<shared::Error> get_refusal() const;
  void enqueue(std::function<void()> run);

  Journal& journal_;
  shared::Scheduler& main_loop_;
  QueueHandle_t queue_ = nullptr;  // PendingJob*, owned by the queue
  TaskHandle_t task_ = nullptr;
  WriterCache cache_;
};

}  // namespace journal
