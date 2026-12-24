#pragma once
// The serial console's reader (design "Device checks without the user"): its own task reads the console UART line by
// line and parses each with app::parse_serial_command. `log-dump` (logbook::print_log_dump, which prints for seconds)
// and `crash` (test builds: a deliberate abort) run right there, off the main loop; every other command goes to
// on_command, which posts it to the main loop (app::run_serial_command). A line over app::kSerialLineMaxBytes, or one
// that is no command, is dropped and logged without its text (it may hold a wifi-join's password). Device only.
#include <functional>

#include "app/model/serial_command.h"

namespace board {

// Once, after start_board (which installs the console UART's driver). has_test_commands: CONFIG_WORKOUT_TEST_COMMANDS.
void start_serial_reader(bool has_test_commands, std::function<void(app::SerialCommand)> on_command);

}  // namespace board
