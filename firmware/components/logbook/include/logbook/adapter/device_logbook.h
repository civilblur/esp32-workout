#pragma once
// The device's logs (GLOSSARY "Log ring", "Event log", "Crash tail"). Device only. Logs stay on the board: nothing
// here shows or sends them; the owner reads them over USB (docs/DEVELOPMENT.md, "Reading the logs").
//
// start_logbook, first thing in app_main:
//  1. After a panic or a watchdog reset, takes the crash tail: the newest 8 KB of the previous run's log ring. The ring
//     lives in PSRAM that a restart leaves as it was (EXT_RAM_NOINIT_ATTR); the panic hook (a wrap of
//     esp_panic_handler) only marks the ring as crashed and writes the data cache back to PSRAM. No flash is written
//     inside the panic handler (the core dump is written there already, and a flash erase from a panic is not safe).
//  2. Starts the log ring afresh and hooks every ESP-IDF log line into it (esp_log_set_vprintf).
//  3. Opens the event log on the `log` partition and writes, at once: the boot record (reset reason, firmware version,
//     crashes in a row) and, after a crash, the panic reason and backtrace from the core dump and the crash tail. A
//     crash or restart loop is limited by the WriteBudget kept in RTC memory (logbook/service/logbook.h): at most 4
//     forced writes and 2 crash tails per hour of running time (summed over the runs), so the loop never overwrites
//     the first crash and the history before it. The boot log's `write budget (…)` line shows its state.
//  4. Starts a low-priority task that runs Logbook::tick every 10 s (a batch at most every 5 min) and a shutdown
//     handler that writes the batch at a software restart.
// Without the `log` partition (a board still on the old partition table) the event log is off and the ring still runs.
#include <cstdint>
#include <optional>

#include "logbook/port/event_log.h"

namespace logbook {

void start_logbook(std::optional<int32_t> crashes_in_a_row);

// The event log for the app (app::AppPorts::event_log), safe from any task; nullptr when it is off.
EventLog* get_event_log();

// The serial command `log-dump`: prints the log ring, then the event log (oldest first) and the records still waiting
// in RAM, to the console with printf (not through the log ring). Any task; the app's calls never wait on the printing.
void print_log_dump();

}  // namespace logbook
