// The device's main loop: one FreeRTOS task that runs posted jobs in order, each under the LVGL lock (esp_lvgl_port),
// so a job may update screens directly. Copied from esp32-music-display's shared/adapter/main_loop.cpp (its free
// functions as shared::MainLoop; the longest job logged every 10 min instead of every minute).
#include "shared/adapter/main_loop.h"

#include <atomic>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace shared {
namespace {

constexpr const char* kLogTag = "main_loop";
constexpr UBaseType_t kMainLoopPriority = 4;  // as esp_lvgl_port's task: they take turns at the LVGL lock
// Core 1, as esp_lvgl_port's task (board.cpp): the panel's bounce-buffer interrupt and Wi-Fi are on core 0. Every job
// holds the LVGL lock, so the two never run at the same time anyway.
constexpr BaseType_t kMainLoopCore = 1;
// A job that holds the LVGL lock this long freezes the screen and touch, and starves the idle task (watchdog).
constexpr int64_t kSlowJobMs = 500;
// The loop wakes at least this often to feed the task watchdog, which panics when the loop hangs (a job that never
// ends, or the LVGL lock never released; CONFIG_ESP_TASK_WDT_TIMEOUT_S).
constexpr TickType_t kWatchdogFeedTicks = pdMS_TO_TICKS(1000);
// The longest job is logged at most this often: what holds the LVGL lock (and stalls the screen) shows up.
constexpr int64_t kLongestJobLogUs = 10LL * 60 * 1'000'000;

std::mutex queue_mutex;
std::deque<Job> ready_jobs;  // guarded by queue_mutex
std::atomic<TaskHandle_t> main_loop_task{nullptr};
// MainLoop::take_job_time's counts, in microseconds (written by the loop, taken by any task; busy_us wraps after 71
// min without a take).
std::atomic<uint32_t> job_count{0};
std::atomic<uint32_t> busy_us{0};
std::atomic<uint32_t> longest_us{0};

std::optional<Job> get_next_job() {
  const std::lock_guard lock(queue_mutex);
  if (ready_jobs.empty()) return std::nullopt;
  Job job = std::move(ready_jobs.front());
  ready_jobs.pop_front();
  return job;
}

void post_ready_job(Job job) {
  {
    const std::lock_guard lock(queue_mutex);
    ready_jobs.push_back(std::move(job));
  }
  if (TaskHandle_t task = main_loop_task.load(); task != nullptr) xTaskNotifyGive(task);
}

void on_main_loop_started(void*) {
  const bool is_watched = esp_task_wdt_add(nullptr) == ESP_OK;
  if (!is_watched) ESP_LOGW(kLogTag, "main loop not on the task watchdog");
  int64_t longest_job_us = 0;
  int64_t longest_job_started_us = 0;  // when it started (since boot): matched against the log, it names the job
  int64_t longest_job_logged_us = esp_timer_get_time();
  for (;;) {
    while (std::optional<Job> job = get_next_job()) {
      lvgl_port_lock(0);
      const int64_t started_us = esp_timer_get_time();
      (*job)();
      job.reset();  // its captures go under the lock too: one may hold a screen's state
      const int64_t ended_us = esp_timer_get_time();
      lvgl_port_unlock();
      const auto job_us = static_cast<uint32_t>(ended_us - started_us);
      job_count.fetch_add(1, std::memory_order_relaxed);
      busy_us.fetch_add(job_us, std::memory_order_relaxed);
      if (job_us > longest_us.load(std::memory_order_relaxed)) longest_us.store(job_us, std::memory_order_relaxed);
      const int64_t job_ms = (ended_us - started_us) / 1000;
      if (job_ms >= kSlowJobMs) {
        ESP_LOGW(kLogTag, "slow job: held the LVGL lock for %lld ms", static_cast<long long>(job_ms));
      }
      if (ended_us - started_us > longest_job_us) {
        longest_job_us = ended_us - started_us;
        longest_job_started_us = started_us;
      }
      if (ended_us - longest_job_logged_us >= kLongestJobLogUs) {
        ESP_LOGI(kLogTag, "longest job %lld ms in the last 10 min, started %lld ms after boot",
                 static_cast<long long>(longest_job_us / 1000), static_cast<long long>(longest_job_started_us / 1000));
        longest_job_us = 0;
        longest_job_logged_us = ended_us;
      }
      if (is_watched) esp_task_wdt_reset();
    }
    if (is_watched) esp_task_wdt_reset();
    ulTaskNotifyTake(pdTRUE, kWatchdogFeedTicks);  // until a job is posted, or time to feed the watchdog
  }
}

// One delayed job: its esp_timer and what to run when it fires.
struct DelayedJob {
  esp_timer_handle_t timer = nullptr;
  Job job;
};

// esp_timer task: hands the job to the main loop, which also deletes the timer (not from its own callback).
void on_delayed_job_fired(void* arg) {
  auto* delayed_job = static_cast<DelayedJob*>(arg);
  post_ready_job([delayed_job] {
    esp_timer_delete(delayed_job->timer);
    Job job = std::move(delayed_job->job);
    delete delayed_job;
    job();
  });
}

}  // namespace

// Internal RAM (kMainLoopStackBytes): xTaskCreatePinnedToCore takes the stack from the internal heap (a task stack in
// PSRAM cannot run flash writes, NVS's included).
void MainLoop::start() {
  if (main_loop_task.load() != nullptr) return;
  TaskHandle_t task = nullptr;
  if (xTaskCreatePinnedToCore(on_main_loop_started, "main_loop", kMainLoopStackBytes, nullptr, kMainLoopPriority,
                              &task, kMainLoopCore) != pdPASS) {
    ESP_LOGE(kLogTag, "main loop task not created");
    abort();  // nothing of the app could run
  }
  main_loop_task.store(task);
  xTaskNotifyGive(task);  // jobs posted before the start
}

JobTime MainLoop::take_job_time() {
  return {.job_count = job_count.exchange(0, std::memory_order_relaxed),
          .busy_ms = busy_us.exchange(0, std::memory_order_relaxed) / 1000,
          .longest_ms = longest_us.exchange(0, std::memory_order_relaxed) / 1000};
}

uint32_t MainLoop::get_unused_stack_bytes() const {
  const TaskHandle_t task = main_loop_task.load();
  return task == nullptr ? 0 : static_cast<uint32_t>(uxTaskGetStackHighWaterMark(task));  // bytes on ESP-IDF
}

void MainLoop::post_delayed_job(uint32_t delay_ms, Job job) {
  if (delay_ms == 0) {
    post_ready_job(std::move(job));
    return;
  }
  auto* delayed_job = new DelayedJob{nullptr, std::move(job)};
  const esp_timer_create_args_t timer_args = {
      .callback = on_delayed_job_fired,
      .arg = delayed_job,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "delayed_job",
      .skip_unhandled_events = false,
  };
  if (esp_timer_create(&timer_args, &delayed_job->timer) != ESP_OK ||
      esp_timer_start_once(delayed_job->timer, static_cast<uint64_t>(delay_ms) * 1000) != ESP_OK) {
    ESP_LOGE(kLogTag, "delayed job timer failed; running the job without its delay");
    if (delayed_job->timer != nullptr) esp_timer_delete(delayed_job->timer);
    post_ready_job(std::move(delayed_job->job));
    delete delayed_job;
  }
}

}  // namespace shared
