// The crash count in RTC memory, as esp32-music-display's main/app_main.cpp keeps its crash_streak_count (the marker,
// the display-started marker); the rule is app::next_crash_count, host-tested.
#include "board/crash_count.h"

#include <type_traits>

#include "app/model/start_plan.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace board {
namespace {

constexpr const char* kLogTag = "crash_count";
// RTC memory holds noise after a power cut: the count is believed only next to this marker.
constexpr uint32_t kCrashCountMarker = 0x43524153;    // "CRAS"
constexpr uint32_t kDisplayStartedMarker = 0x44495350;  // "DISP"

RTC_NOINIT_ATTR uint32_t crash_count_marker;
RTC_NOINIT_ATTR int32_t crash_count;
RTC_NOINIT_ATTR uint32_t display_started_marker;
// RTC noinit memory keeps them only if nothing runs over them at a start: no constructor (a type with initializers
// would get one, run before app_main; the logbook's write budget lost its words that way).
static_assert(std::is_trivially_default_constructible_v<decltype(crash_count_marker)> &&
              std::is_trivially_default_constructible_v<decltype(crash_count)> &&
              std::is_trivially_default_constructible_v<decltype(display_started_marker)>);

bool is_read = false;
CrashStart crash_start{};
bool was_display_started = false;

app::ResetKind to_reset_kind(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return app::ResetKind::power_on;
    case ESP_RST_SW: return app::ResetKind::software;
    case ESP_RST_PANIC:
    case ESP_RST_CPU_LOCKUP: return app::ResetKind::panic;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return app::ResetKind::watchdog;
    case ESP_RST_BROWNOUT:
    case ESP_RST_PWR_GLITCH: return app::ResetKind::brownout;
    default: return app::ResetKind::other;
  }
}

}  // namespace

CrashStart read_crash_start() {
  if (is_read) return crash_start;
  is_read = true;
  const bool has_marker = crash_count_marker == kCrashCountMarker;
  was_display_started = has_marker && display_started_marker == kDisplayStartedMarker;
  crash_count = app::next_crash_count(crash_count, to_reset_kind(esp_reset_reason()), has_marker);
  crash_count_marker = kCrashCountMarker;
  display_started_marker = 0;  // set again once this start's display runs
  const app::CrashStartMode mode = app::get_crash_start_mode(crash_count, was_display_started);
  crash_start = {.crashes_in_a_row = crash_count, .is_safe_start = mode == app::CrashStartMode::safe};
  return crash_start;
}

void wait_after_crashes_before_display() {
  const CrashStart start = read_crash_start();
  if (app::get_crash_start_mode(start.crashes_in_a_row, was_display_started) != app::CrashStartMode::wait) return;
  ESP_LOGE(kLogTag, "%d crashes in a row before the display started: waiting %d min, then a restart",
           static_cast<int>(start.crashes_in_a_row), static_cast<int>(app::kCrashWaitMs / 60'000));
  vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>(app::kCrashWaitMs)));
  esp_restart();
}

void note_display_started() {
  const CrashStart start = read_crash_start();
  if (!app::marks_display_started(app::get_crash_start_mode(start.crashes_in_a_row, was_display_started))) return;
  display_started_marker = kDisplayStartedMarker;
}

void clear_crash_count() {
  if (crash_count == 0) return;
  crash_count = 0;
  ESP_LOGI(kLogTag, "running %d min: crashes in a row cleared", static_cast<int>(app::kCrashCountClearMs / 60'000));
}

}  // namespace board
