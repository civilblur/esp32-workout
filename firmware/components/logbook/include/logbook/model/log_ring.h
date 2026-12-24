#pragma once
// The log ring (GLOSSARY "Log ring"): the newest log lines in a fixed block of slots someone else owns (the device:
// 256 KB of PSRAM that a restart after a crash leaves as it was; tests: an array). The device's log hook writes each
// ESP-IDF log line here (logbook/adapter, which owns the lock). Never written to flash, except its newest 8 KB at a
// crash (the crash tail), read at the next start from the slots alone. Pure: no lock, no allocation.
// Copied from esp32-music-display's shared/model/log_ring.h, without the log viewer's filter, counts and time column.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace logbook {

// From the ESP-IDF log prefix's letter (E, W, I, D, V); none = a line without the prefix.
enum class LogLevel : uint8_t { none, error, warning, info, debug, verbose };

inline constexpr size_t kLogLineTextMaxBytes = 118;     // a slot is 128 bytes
inline constexpr size_t kLogRingLineCount = 2048;       // 256 KB of slots
inline constexpr size_t kLogPendingTextMaxBytes = 192;  // a line written in pieces, joined; past it cut
inline constexpr uint32_t kLogPendingMaxS = 2;          // a piece without its line end is kept as it is after this
inline constexpr size_t kCrashTailMaxBytes = 8 * 1024;  // the crash tail's text

// One kept line: the tag and message (`wifi: connected`), without the level letter, the `(12345) ` timestamp, ANSI
// colour codes and the line end; cut with `…` when longer than kLogLineTextMaxBytes.
struct LogLine {
  uint32_t sequence = 0;  // count of lines written before it: 0 for the first line since start
  uint32_t uptime_s = 0;  // seconds since start, when it was logged
  LogLevel level = LogLevel::none;
  uint8_t text_bytes = 0;
  std::array<char, kLogLineTextMaxBytes> text{};

  std::string_view get_text() const { return {text.data(), text_bytes}; }
};

// The ring over its slots. The oldest line is overwritten once every slot is used.
class LogRing final {
 public:
  explicit LogRing(std::span<LogLine> slots) : slots_(slots) {}

  // Keeps one raw log line (as ESP-IDF formats it: `I (12345) wifi: connected\n`). An empty line is skipped, and so is a
  // debug or verbose line of a tag in shared::kSecretLogTags (it may hold the bearer token).
  void apply_log_text(uint32_t uptime_s, std::string_view raw_text);

  // One piece of log output as one vprintf call wrote it, by the writing task (writer_id). Most calls are a whole
  // line; the Wi-Fi library writes `W (1706) wifi:` and then its message ending in `\n`. Pieces of one writer are
  // joined until a line end, or until that writer starts a new prefixed line. One line can wait at a time: another
  // writer's whole line is kept at once (the waiting one keeps waiting); another writer's piece keeps the waiting
  // line as it is first.
  void apply_log_part(uint32_t uptime_s, uintptr_t writer_id, std::string_view part);

  // The waiting line, kLogPendingMaxS after it started without its line end coming: kept as it is.
  void apply_stale_log_part(uint32_t now_s);

  // Lines [get_line_begin(), get_line_end()) are kept.
  uint32_t get_line_end() const { return line_end_; }
  uint32_t get_line_begin() const;
  // A copy of the line; nullopt when it was overwritten or not written yet.
  std::optional<LogLine> get_line(uint32_t sequence) const;

 private:
  void apply_pending_text();  // keeps the waiting line and clears it
  void set_pending_text(uint32_t uptime_s, uintptr_t writer_id, std::string_view part);

  struct PendingText {
    std::array<char, kLogPendingTextMaxBytes> text{};
    size_t text_bytes = 0;
    uint32_t uptime_s = 0;
    uintptr_t writer_id = 0;
    bool is_waiting = false;
  };

  std::span<LogLine> slots_;
  PendingText pending_;
  uint32_t line_end_ = 0;
};

// The level from a raw line's first letter when the ESP-IDF prefix (`I (`) follows; none otherwise.
LogLevel to_log_level(std::string_view raw_text);

// The dump's level column: E, W, I, D, V; '-' for none.
char to_log_level_letter(LogLevel level);

// The line `sequence` of a ring whose line end was `line_end`, read from its slots alone (after a restart: slots that
// may hold noise). nullopt when the slot does not hold that line whole.
std::optional<LogLine> read_ring_line(std::span<const LogLine> slots, uint32_t line_end, uint32_t sequence);

// The first line of the crash tail: the newest lines whose text adds up to at most max_text_bytes, back to the first
// slot that does not hold its line. line_end when there is none.
uint32_t find_crash_tail_begin(std::span<const LogLine> slots, uint32_t line_end, size_t max_text_bytes);

}  // namespace logbook
