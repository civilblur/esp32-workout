#include "journal/adapter/worker_journal_writer.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "esp_log.h"

namespace journal {
namespace {

constexpr const char* kLogTag = "journal";
constexpr UBaseType_t kTaskPriority = 1;        // below the main loop
constexpr UBaseType_t kQueueLength = 8;

}  // namespace

WorkerJournalWriter::WorkerJournalWriter(Journal& journal, shared::Scheduler& main_loop)
    : journal_(journal), main_loop_(main_loop) {
  queue_ = xQueueCreate(kQueueLength, sizeof(PendingJob*));
  if (queue_ != nullptr && xTaskCreate(run_task, "journal", kTaskStackBytes, this, kTaskPriority, &task_) == pdPASS) {
    return;
  }
  ESP_LOGE(kLogTag, "writer task not created: every journal job fails");
  if (queue_ != nullptr) vQueueDelete(queue_);
  queue_ = nullptr;
}

// The values a job changes are read on the journal task, the only one that changes them, and cached on the main loop
// by the job that delivers its result.
void WorkerJournalWriter::append(std::vector<Record> records, AppendKind kind,
                                 std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  cache_.begin_append();
  if (const auto refusal = get_refusal()) {
    cache_.finish_later(main_loop_, std::nullopt, std::move(on_done), std::unexpected(*refusal));
    return;
  }
  enqueue([this, records = std::move(records), kind, on_done = std::move(on_done)]() mutable {
    auto result = journal_.append(std::move(records), kind);
    cache_.finish_later(main_loop_, read_journal_values(journal_), std::move(on_done), std::move(result));
  });
}

void WorkerJournalWriter::read_outbox(uint64_t after_seq, size_t max_count,
                                      std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  cache_.begin_job();
  if (const auto refusal = get_refusal()) {
    cache_.finish_job_later(main_loop_, std::nullopt, [on_done = std::move(on_done), error = *refusal] {
      on_done(std::unexpected(error));
    });
    return;
  }
  enqueue([this, after_seq, max_count, on_done = std::move(on_done)]() mutable {
    auto result = journal_.read_outbox(after_seq, max_count);
    cache_.finish_job_later(
        main_loop_, std::nullopt,
        [on_done = std::move(on_done), result = std::move(result)]() mutable { on_done(std::move(result)); });
  });
}

void WorkerJournalWriter::write_sync_marks(SyncMarks marks, std::function<void(shared::Result<void>)> on_done) {
  cache_.begin_job();
  if (const auto refusal = get_refusal()) {
    cache_.finish_job_later(main_loop_, std::nullopt, [on_done = std::move(on_done), error = *refusal] {
      on_done(std::unexpected(error));
    });
    return;
  }
  enqueue([this, marks = std::move(marks), on_done = std::move(on_done)]() mutable {
    const auto result = journal_.write_sync_marks(marks);
    cache_.finish_job_later(main_loop_, read_journal_values(journal_),
                            [on_done = std::move(on_done), result] { on_done(result); });
  });
}

std::optional<shared::Error> WorkerJournalWriter::get_refusal() const {
  if (queue_ == nullptr) return shared::Error::storage_failed;
  if (uxQueueSpacesAvailable(queue_) == 0) return shared::Error::busy;
  return std::nullopt;
}

void WorkerJournalWriter::enqueue(std::function<void()> run) {
  auto pending = std::make_unique<PendingJob>(PendingJob{std::move(run)});
  PendingJob* item = pending.release();  // the task's now
  // Cannot fail: get_refusal saw a free slot and only the task takes from the queue since.
  xQueueSend(queue_, &item, 0);
}

void WorkerJournalWriter::run_task(void* writer) { static_cast<WorkerJournalWriter*>(writer)->run_jobs(); }

void WorkerJournalWriter::run_jobs() {
  for (;;) {
    PendingJob* item = nullptr;
    if (xQueueReceive(queue_, &item, portMAX_DELAY) != pdTRUE) continue;
    const std::unique_ptr<PendingJob> pending(item);
    pending->run();
  }
}

}  // namespace journal
