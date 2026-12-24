#pragma once
// Inside logbook/adapter: the log ring in PSRAM, its log hook and the panic hook (esp_log_hook.cpp), for
// device_logbook.cpp.
#include <cstdint>
#include <string>
#include <vector>

namespace logbook {

struct CrashTailLine {
  uint32_t uptime_s = 0;  // the crashed run's uptime
  std::string text;       // "E tag: message": the level letter and the line
};

// The previous run's crash tail, when it crashed (is_crash_reset) and its panic hook marked the ring; else empty.
// Call once, before start_log_ring.
std::vector<CrashTailLine> take_crash_tail(bool is_crash_reset);

// Clears the ring and hooks the ESP-IDF log output into it.
void start_log_ring();

// Prints the ring's lines, oldest first, with printf (log-dump).
void print_log_ring();

}  // namespace logbook
