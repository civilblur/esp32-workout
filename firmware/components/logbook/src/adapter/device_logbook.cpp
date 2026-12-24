// start_logbook, get_event_log, print_log_dump (logbook/adapter/device_logbook.h).
#include "logbook/adapter/device_logbook.h"

#include <cinttypes>
#include <cstdio>
#include <ctime>
#include <new>
#include <span>
#include <string>
#include <vector>

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_core_dump.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "log_hook.h"
#include "logbook/service/logbook.h"
#include "partition_log_flash.h"

namespace logbook {
namespace {

constexpr const char* kLogTag = "logbook";
constexpr uint32_t kTickPeriodMs = 10'000;
constexpr uint32_t kTaskStackBytes = 4 * 1024;
constexpr UBaseType_t kTaskPriority = 1;  // below the main loop and LVGL: a flash erase never delays a frame's work
constexpr TickType_t kShutdownWait = pdMS_TO_TICKS(500);

class DeviceClock final : public shared::Clock {
 public:
  int64_t get_unix_s() const override { return static_cast<int64_t>(std::time(nullptr)); }
  int64_t get_uptime_ms() const override { return esp_timer_get_time() / 1000; }
};

DeviceClock device_clock;

// The forced writes' budget across crash and restart loops (Logbook's WriteBudget), in RTC memory: a crash or a
// restart keeps it (as the crash count's), a power cut clears it (the marker and CRC then fail, and it starts afresh).
// RTC memory holds the plain SavedWriteBudget, never a WriteBudget: its `= 0` initializers would give the global a
// constructor, which zeroed the words at every start (the board's crash test). The window is the running time the
// logbook adds up, not a clock: none runs on through every reset.
RTC_NOINIT_ATTR SavedWriteBudget saved_budget;  // a plain block (SavedWriteBudget's static_assert)
WriteBudget budget;                              // the Logbook's, copied from and to saved_budget

// Called after every Logbook call that may change the budget.
void save_budget() { save_write_budget(budget, saved_budget); }

PartitionLogFlash* log_flash = nullptr;
Logbook* logbook = nullptr;
SemaphoreHandle_t logbook_lock = nullptr;

// Holds the lock for its life.
class LockedLogbook {
 public:
  explicit LockedLogbook(TickType_t wait = portMAX_DELAY)
      : is_held_(logbook_lock != nullptr && xSemaphoreTake(logbook_lock, wait) == pdTRUE) {}
  ~LockedLogbook() {
    if (is_held_) xSemaphoreGive(logbook_lock);
  }
  LockedLogbook(const LockedLogbook&) = delete;
  LockedLogbook& operator=(const LockedLogbook&) = delete;
  explicit operator bool() const { return is_held_; }

 private:
  bool is_held_;
};

// The app's calls, from the main loop, under the lock (they only queue records in RAM).
class LockedEventLog final : public EventLog {
 public:
  void note_link(shared::LinkState link) override {
    if (LockedLogbook held{}; held) logbook->note_link(link);
  }
  void note_fetch_failure(shared::Error error) override {
    if (LockedLogbook held{}; held) logbook->note_fetch_failure(error);
  }
  void note_clock_set(std::string_view source) override {
    if (LockedLogbook held{}; held) logbook->note_clock_set(source);
  }
  void note_setting(std::string_view name_space, std::string_view key, SettingChange change) override {
    if (LockedLogbook held{}; held) logbook->note_setting(name_space, key, change);
  }
};

LockedEventLog locked_event_log;
bool is_event_log_on = false;

const char* to_reset_text(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_EXT: return "reset pin";
    default: return "other";
  }
}

// The resets that went through the panic handler (and wrote a core dump).
bool is_crash_reset(esp_reset_reason_t reason) {
  return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
}

// The crash summary from the core dump the panic just wrote: its reason, and the crashed task with its backtrace.
void note_crash_summary(Logbook& book) {
  char reason[kRecordTextMaxBytes + 1] = "";
  if (esp_core_dump_get_panic_reason(reason, sizeof reason) == ESP_OK) {
    char text[kRecordTextMaxBytes + 1];
    std::snprintf(text, sizeof text, "panic: %s", reason);
    book.note_crash(text);
  }
  auto* summary = static_cast<esp_core_dump_summary_t*>(heap_caps_malloc(sizeof(esp_core_dump_summary_t), MALLOC_CAP_8BIT));
  if (summary == nullptr) return;
  if (esp_core_dump_get_summary(summary) == ESP_OK) {
    char text[kRecordTextMaxBytes + 1];
    int length = std::snprintf(text, sizeof text, "task=%.16s pc=0x%08" PRIx32 " bt=", summary->exc_task, summary->exc_pc);
    const uint32_t depth = summary->exc_bt_info.depth < 16 ? summary->exc_bt_info.depth : 16;
    for (uint32_t index = 0; index < depth && length > 0 && static_cast<size_t>(length) < sizeof text; ++index) {
      length += std::snprintf(text + length, sizeof text - static_cast<size_t>(length), "%s0x%08" PRIx32,
                              index == 0 ? "" : " ", summary->exc_bt_info.bt[index]);
    }
    book.note_crash(text);
  } else {
    book.note_crash("no core dump summary");
  }
  heap_caps_free(summary);
}

void on_tick_task_started(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kTickPeriodMs));
    shared::Result<void> ticked;
    if (LockedLogbook held{}; held) {
      ticked = logbook->tick();
      save_budget();  // a batch takes the skipped count
    }
    if (!ticked) ESP_LOGW(kLogTag, "event log write failed: %s", shared::to_error_name(ticked.error()).data());
  }
}

// esp_restart: the waiting records go to flash first.
void on_shutdown() {
  if (LockedLogbook held{kShutdownWait}; held) {
    logbook->note_restart("software");
    (void)logbook->flush_forced();
    save_budget();
  }
}

void format_time(const LogRecord& record, char* out, size_t size) {
  if (record.time_base == TimeBase::unix) {
    const std::time_t time = record.time_s;
    std::tm utc{};
    gmtime_r(&time, &utc);
    std::strftime(out, size, "%Y-%m-%d %H:%M:%S UTC", &utc);
    return;
  }
  const uint32_t s = record.time_s;
  std::snprintf(out, size, "%s %ud%02u:%02u:%02u", record.time_base == TimeBase::previous_run ? "prev" : "up",
                static_cast<unsigned>(s / 86400), static_cast<unsigned>(s / 3600 % 24),
                static_cast<unsigned>(s / 60 % 60), static_cast<unsigned>(s % 60));
}

std::string format_record(const LogRecord& record) {
  char time[32];
  format_time(record, time, sizeof time);
  const std::string_view kind = to_log_kind_name(record.kind);
  char line[sizeof time + 16 + kRecordTextMaxBytes + 8];
  std::snprintf(line, sizeof line, "%-23s  %-11.*s  %.*s", time, static_cast<int>(kind.size()), kind.data(),
                static_cast<int>(record.text.size()), record.text.data());
  return line;
}

}  // namespace

void start_logbook(std::optional<int32_t> crashes_in_a_row) {
  const esp_reset_reason_t reason = esp_reset_reason();
  const bool is_crash = is_crash_reset(reason);
  const std::vector<CrashTailLine> tail = take_crash_tail(is_crash);
  start_log_ring();

  const esp_partition_t* partition = find_log_partition();
  if (partition == nullptr) {
    ESP_LOGW(kLogTag, "event log off: no log partition (flash the partition table of partitions.csv)");
    return;
  }
  void* work = heap_caps_malloc(kLogbookWorkBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  logbook_lock = xSemaphoreCreateMutex();
  log_flash = new (std::nothrow) PartitionLogFlash(*partition);
  if (work != nullptr && log_flash != nullptr) {
    logbook = new (std::nothrow)
        Logbook(*log_flash, device_clock, std::span<uint8_t>(static_cast<uint8_t*>(work), kLogbookWorkBytes));
  }
  if (logbook == nullptr || logbook_lock == nullptr) {
    ESP_LOGW(kLogTag, "event log off: no memory for it");
    return;
  }
  const bool is_power_cut = reason == ESP_RST_POWERON || reason == ESP_RST_BROWNOUT;
  const std::optional<WriteBudget> saved = is_power_cut ? std::nullopt : read_write_budget(saved_budget);
  const bool is_budget_kept = saved.has_value();
  budget = saved.value_or(WriteBudget{});
  logbook->set_write_budget(&budget);  // counts this start (and resets a noise budget)
  if (const shared::Result<void> opened = logbook->open(); !opened) {
    ESP_LOGW(kLogTag, "event log off: the log partition cannot be read (%s)", shared::to_error_name(opened.error()).data());
    return;
  }
  logbook->get_health = [] {
    return HealthReading{
        .internal_lowest_bytes = static_cast<uint32_t>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
        .psram_lowest_bytes = static_cast<uint32_t>(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM))};
  };
  logbook->note_boot({.reset_reason = to_reset_text(reason),
                      .firmware = esp_app_get_description()->version,
                      .crashes_in_a_row = crashes_in_a_row});
  bool has_tail = false;
  if (is_crash) {
    note_crash_summary(*logbook);
    // A crash loop: the full tail for the first crashes of the hour only (Logbook's WriteBudget).
    has_tail = !tail.empty() && take_crash_tail_budget(budget);
    if (has_tail) {
      for (const CrashTailLine& line : tail) logbook->note_crash_line(line.uptime_s, line.text);
    }
  }
  // A start writes at once (boots are rare, and the record of one that crashes within 5 min must not be lost), up to
  // kForcedFlushesPerHourMax an hour; past that the records wait for the 5-minute batch.
  const int32_t skipped_before = budget.skipped_flushes;
  const shared::Result<void> flushed = logbook->flush_forced();
  const bool is_written = budget.skipped_flushes != skipped_before + 1;  // a skip only counts up
  save_budget();
  if (!flushed) {
    ESP_LOGW(kLogTag, "event log: boot record not written (%s)", shared::to_error_name(flushed.error()).data());
  }
  ESP_LOGI(kLogTag, "event log: %u KB in the log partition; boot record%s %s", static_cast<unsigned>(partition->size / 1024),
           has_tail ? ", crash summary and crash tail" : is_crash ? " and crash summary" : "",
           is_written ? "written" : "waits for the 5-minute batch (over the hourly limit of forced writes)");
  ESP_LOGI(kLogTag,
           "write budget (%s): start %d, running %d of %d s, forced writes %d of %d, crash tails %d of %d, "
           "skipped writes %d, skipped tails %d",
           is_budget_kept ? "kept" : is_power_cut ? "new after a power cut" : "new: none in RTC memory",
           static_cast<int>(budget.starts), static_cast<int>(budget.window_up_s), static_cast<int>(kBudgetWindowS),
           static_cast<int>(budget.forced_flushes), static_cast<int>(kForcedFlushesPerHourMax),
           static_cast<int>(budget.crash_tails), static_cast<int>(kCrashTailsPerHourMax),
           static_cast<int>(budget.skipped_flushes), static_cast<int>(budget.skipped_tails));
  is_event_log_on = true;
  if (xTaskCreatePinnedToCore(on_tick_task_started, "logbook", kTaskStackBytes, nullptr, kTaskPriority, nullptr, 1) !=
      pdPASS) {
    ESP_LOGW(kLogTag, "event log: no task; records go to flash only at a restart");
  }
  esp_register_shutdown_handler(on_shutdown);
}

EventLog* get_event_log() { return is_event_log_on ? &locked_event_log : nullptr; }

void print_log_dump() {
  print_log_ring();
  if (!is_event_log_on) {
    std::printf("log-dump: event log off\nlog-dump: end\n");
    return;
  }
  // The flash through a second reader: the printing (seconds at 115200 baud) never holds the app's lock. A sector the
  // logbook writes meanwhile may end early in this dump; tools/device.sh logs reads the partition whole.
  void* work = heap_caps_malloc(kLogbookWorkBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (work != nullptr) {
    Logbook reader(*log_flash, device_clock, std::span<uint8_t>(static_cast<uint8_t*>(work), kLogbookWorkBytes));
    std::printf("log-dump: event log, oldest first\n");
    if (reader.open()) {
      size_t count = 0;
      (void)reader.visit_records([&count](const LogRecord& record) {
        std::printf("%s\n", format_record(record).c_str());
        ++count;
      });
      std::printf("log-dump: %u records in flash\n", static_cast<unsigned>(count));
    }
    heap_caps_free(work);
  }
  std::vector<std::string> waiting;  // at most kPendingMaxBytes of records
  if (LockedLogbook held{}; held) {
    logbook->visit_pending([&waiting](const LogRecord& record) { waiting.push_back(format_record(record)); });
  }
  std::printf("log-dump: waiting in RAM, %u records\n", static_cast<unsigned>(waiting.size()));
  for (const std::string& line : waiting) std::printf("%s\n", line.c_str());
  std::printf("log-dump: end\n");
}

}  // namespace logbook
