#pragma once
// The device's JournalWriter: a flash write takes too long for the main loop (it holds the LVGL lock), so appends run
// on a task of their own. Device only.
//
// Once this writer exists, the main loop never calls Journal's getters: that task writes what they read. It uses this
// writer's cached values (get_status, get_last_seq, get_newest_change_ms), which change only in the job that runs an
// append's on_done, and at refresh_status after the open.
#include <cstdint>
#include <functional>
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

  // busy (through on_done) when 8 appends are already waiting.
  void append(std::vector<Record> records, AppendKind kind,
              std::function<void(shared::Result<std::vector<Record>>)> on_done) override;
  RecordId make_record_id() override { return journal_.make_record_id(); }
  // As of the last finished append or refresh_status; before either: unavailable, 0, 0.
  JournalStatus get_status() const override { return cache_.get().status; }
  uint64_t get_last_seq() const override { return cache_.get().last_seq; }
  int64_t get_newest_change_ms() const override { return cache_.get().newest_change_ms; }
  bool is_busy() const override { return cache_.is_busy(); }

  // The least free stack its task has had so far; 0 when the task was not created.
  uint32_t get_unused_stack_bytes() const { return task_ != nullptr ? uxTaskGetStackHighWaterMark(task_) : 0; }

  // Reads the journal's values into the cache. Only while no append is queued: after the journal is opened.
  void refresh_status() { cache_.set(read_journal_values(journal_)); }

 private:
  struct PendingAppend {
    std::vector<Record> records;
    AppendKind kind;
    std::function<void(shared::Result<std::vector<Record>>)> on_done;
  };

  static void run_task(void* writer);
  void run_appends();

  Journal& journal_;
  shared::Scheduler& main_loop_;
  QueueHandle_t queue_ = nullptr;  // PendingAppend*, owned by the queue
  TaskHandle_t task_ = nullptr;
  WriterCache cache_;
};

}  // namespace journal
