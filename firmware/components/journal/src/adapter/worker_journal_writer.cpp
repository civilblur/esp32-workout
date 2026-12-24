#include "journal/adapter/worker_journal_writer.h"

#include <cstdint>
#include <memory>
#include <utility>

#include "esp_log.h"
#include "freertos/task.h"

namespace journal {
namespace {

constexpr const char* kLogTag = "journal";
constexpr uint32_t kTaskStackBytes = 8 * 1024;  // internal RAM (xTaskCreate): a task that writes flash
constexpr UBaseType_t kTaskPriority = 1;        // below the main loop
constexpr UBaseType_t kQueueLength = 8;

}  // namespace

WorkerJournalWriter::WorkerJournalWriter(Journal& journal, shared::Scheduler& main_loop)
    : journal_(journal), main_loop_(main_loop) {
  queue_ = xQueueCreate(kQueueLength, sizeof(PendingAppend*));
  if (queue_ != nullptr && xTaskCreate(run_task, "journal", kTaskStackBytes, this, kTaskPriority, nullptr) == pdPASS) {
    return;
  }
  ESP_LOGE(kLogTag, "writer task not created: every append fails");
  if (queue_ != nullptr) vQueueDelete(queue_);
  queue_ = nullptr;
}

void WorkerJournalWriter::append(std::vector<Record> records, AppendKind kind,
                                 std::function<void(shared::Result<std::vector<Record>>)> on_done) {
  ++pending_count_;
  if (queue_ == nullptr) {
    finish_later(std::move(on_done), std::unexpected(shared::Error::storage_failed), status_);
    return;
  }
  auto pending = std::make_unique<PendingAppend>(PendingAppend{std::move(records), kind, std::move(on_done)});
  PendingAppend* item = pending.get();
  if (xQueueSend(queue_, &item, 0) != pdTRUE) {
    finish_later(std::move(pending->on_done), std::unexpected(shared::Error::busy), status_);
    return;
  }
  pending.release();  // the task's now
}

void WorkerJournalWriter::run_task(void* writer) { static_cast<WorkerJournalWriter*>(writer)->run_appends(); }

void WorkerJournalWriter::run_appends() {
  for (;;) {
    PendingAppend* item = nullptr;
    if (xQueueReceive(queue_, &item, portMAX_DELAY) != pdTRUE) continue;
    const std::unique_ptr<PendingAppend> pending(item);
    auto result = journal_.append(std::move(pending->records), pending->kind);
    // The status is read here, on the only task that changes it, and cached on the main loop by the job.
    finish_later(std::move(pending->on_done), std::move(result), journal_.get_status());
  }
}

void WorkerJournalWriter::finish_later(std::function<void(shared::Result<std::vector<Record>>)> on_done,
                                       shared::Result<std::vector<Record>> result, JournalStatus status) {
  main_loop_.post_job([this, status, on_done = std::move(on_done), result = std::move(result)]() mutable {
    status_ = status;
    --pending_count_;
    on_done(std::move(result));
  });
}

}  // namespace journal
