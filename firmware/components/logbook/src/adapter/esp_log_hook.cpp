// The log ring in PSRAM, its log hook and the panic hook. The log hook is copied from esp32-music-display's
// shared/adapter/log_capture.cpp (a short critical section, no allocation, then the output that was there before).
//
// The ring's 256 KB sit in PSRAM's noinit section (EXT_RAM_NOINIT_ATTR): a panic or watchdog restart resets only the
// CPUs, so the PSRAM keeps them, and the memory test at boot skips that section. The panic hook marks the ring as
// crashed with its line end and writes the data cache back (PSRAM is cached write-back: lines still in the cache would
// be lost at the reset). At the next start take_crash_tail reads the newest 8 KB from the slots, checking each one.
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <new>
#include <span>
#include <type_traits>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "log_hook.h"
#include "logbook/model/log_ring.h"
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3
#include "esp32s3/rom/cache.h"
#endif

#if !CONFIG_SPIRAM_ALLOW_NOINIT_SEG_EXTERNAL_MEMORY
#error "the log ring needs CONFIG_SPIRAM_ALLOW_NOINIT_SEG_EXTERNAL_MEMORY (sdkconfig.defaults)"
#endif

namespace logbook {
namespace {

constexpr const char* kLogTag = "logbook";
constexpr size_t kFormatBufferBytes = 160;  // a formatted line; longer ones are cut
constexpr uint32_t kRingMagic = 0x474E4952;    // "RING": the ring was started this run
constexpr uint32_t kCrashMarker = 0x48534352;  // "RCSH": the panic hook ran

struct RingHeader {
  uint32_t magic;
  uint32_t crash_marker;
  uint32_t crash_line_end;
  uint32_t crash_check;  // ~(crash_marker ^ crash_line_end)
};

struct RingLayout {
  RingHeader header;
  alignas(LogRing) unsigned char ring[sizeof(LogRing)];
  LogLine slots[kLogRingLineCount];
};

// Raw bytes, so no constructor runs at boot over the previous run's lines.
alignas(8) EXT_RAM_NOINIT_ATTR unsigned char ring_block[sizeof(RingLayout)];
static_assert(std::is_trivially_default_constructible_v<decltype(ring_block)>,
              "kept in PSRAM noinit memory: nothing may run over it at a start");

RingLayout& get_layout() { return *reinterpret_cast<RingLayout*>(ring_block); }

portMUX_TYPE ring_lock = portMUX_INITIALIZER_UNLOCKED;
std::atomic<LogRing*> captured_ring{nullptr};
vprintf_like_t forwarded_output = nullptr;
bool is_panic_hook_entered = false;

uint32_t get_uptime_s() { return static_cast<uint32_t>(esp_timer_get_time() / 1000000); }

// Kept out of on_log_written's frame, so the forwarded output's stack use doesn't add the buffer.
[[gnu::noinline]] void capture_log_line(LogRing& ring, const char* format, va_list args) {
  char text[kFormatBufferBytes];
  const int length = std::vsnprintf(text, sizeof text, format, args);
  if (length <= 0) return;
  const size_t text_bytes = std::min(static_cast<size_t>(length), sizeof text - 1);
  const uint32_t uptime_s = get_uptime_s();
  const auto writer_id = reinterpret_cast<uintptr_t>(xTaskGetCurrentTaskHandle());
  portENTER_CRITICAL_SAFE(&ring_lock);
  ring.apply_stale_log_part(uptime_s);
  ring.apply_log_part(uptime_s, writer_id, std::string_view(text, text_bytes));
  portEXIT_CRITICAL_SAFE(&ring_lock);
}

// The vprintf hook: any task, any time after start_log_ring.
int on_log_written(const char* format, va_list args) {
  if (LogRing* ring = captured_ring.load(std::memory_order_acquire); ring != nullptr) {
    va_list capture_args;
    va_copy(capture_args, args);
    capture_log_line(*ring, format, capture_args);
    va_end(capture_args);
  }
  return forwarded_output != nullptr ? forwarded_output(format, args) : std::vprintf(format, args);
}

// From the panic handler: no lock (the other core is stalled, maybe inside the hook), no allocation, no flash.
void mark_ring_crashed() {
  LogRing* ring = captured_ring.load(std::memory_order_acquire);
  RingHeader& header = get_layout().header;
  if (ring == nullptr || header.magic != kRingMagic) return;
  const uint32_t line_end = ring->get_line_end();
  header.crash_line_end = line_end;
  header.crash_marker = kCrashMarker;
  header.crash_check = ~(kCrashMarker ^ line_end);
#if CONFIG_IDF_TARGET_ESP32S3
  Cache_WriteBack_All();  // the ROM call ESP-IDF's own sleep code uses on the S3; takes no lock
#endif
}

}  // namespace

std::vector<CrashTailLine> take_crash_tail(bool is_crash_reset) {
  std::vector<CrashTailLine> lines;
  const RingHeader& header = get_layout().header;
  if (!is_crash_reset || header.magic != kRingMagic || header.crash_marker != kCrashMarker ||
      header.crash_check != ~(kCrashMarker ^ header.crash_line_end)) {
    return lines;
  }
  const std::span<const LogLine> slots(get_layout().slots, kLogRingLineCount);
  const uint32_t end = header.crash_line_end;
  const uint32_t begin = find_crash_tail_begin(slots, end, kCrashTailMaxBytes);
  lines.reserve(end - begin);  // at most kLogRingLineCount lines, kCrashTailMaxBytes of text
  for (uint32_t sequence = begin; sequence < end; ++sequence) {
    const std::optional<LogLine> line = read_ring_line(slots, end, sequence);
    if (!line) continue;
    std::string text(1, to_log_level_letter(line->level));
    text += ' ';
    text += line->get_text();
    lines.push_back({.uptime_s = line->uptime_s, .text = std::move(text)});
  }
  return lines;
}

void start_log_ring() {
  if (captured_ring.load(std::memory_order_acquire) != nullptr) return;
  RingLayout& layout = get_layout();
  layout.header = {};
  for (LogLine& slot : layout.slots) new (&slot) LogLine{};
  auto* ring = new (layout.ring) LogRing(std::span<LogLine>(layout.slots, kLogRingLineCount));
  layout.header.magic = kRingMagic;
  captured_ring.store(ring, std::memory_order_release);
  forwarded_output = esp_log_set_vprintf(on_log_written);
  ESP_LOGI(kLogTag, "log ring: %u lines in PSRAM (%u KB)", static_cast<unsigned>(kLogRingLineCount),
           static_cast<unsigned>(sizeof(layout.slots) / 1024));
}

void print_log_ring() {
  LogRing* ring = captured_ring.load(std::memory_order_acquire);
  if (ring == nullptr) return;
  portENTER_CRITICAL(&ring_lock);
  const uint32_t begin = ring->get_line_begin();
  const uint32_t end = ring->get_line_end();
  portEXIT_CRITICAL(&ring_lock);
  std::printf("log-dump: log ring, %u lines\n", static_cast<unsigned>(end - begin));
  for (uint32_t sequence = begin; sequence < end; ++sequence) {
    portENTER_CRITICAL(&ring_lock);
    const std::optional<LogLine> line = ring->get_line(sequence);  // one 128-byte copy
    portEXIT_CRITICAL(&ring_lock);
    if (!line) continue;  // overwritten while printing
    const uint32_t up = line->uptime_s;
    std::printf("up %ud%02u:%02u:%02u  %c %.*s\n", static_cast<unsigned>(up / 86400),
                static_cast<unsigned>(up / 3600 % 24), static_cast<unsigned>(up / 60 % 60),
                static_cast<unsigned>(up % 60), to_log_level_letter(line->level), static_cast<int>(line->text_bytes),
                line->text.data());
  }
}

}  // namespace logbook

// The panic hook: marks the ring, then ESP-IDF's handler (the panic print, the core dump, the restart).
extern "C" void __real_esp_panic_handler(void* info);
extern "C" void __wrap_esp_panic_handler(void* info) {
  if (!logbook::is_panic_hook_entered) {  // a fault inside the hook goes straight on
    logbook::is_panic_hook_entered = true;
    logbook::mark_ring_crashed();
  }
  __real_esp_panic_handler(info);
}
