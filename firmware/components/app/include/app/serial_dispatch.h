#pragma once
// Runs the serial console's commands (app/model/serial_command.h) on the main loop, on the running app: the device's
// serial reader (components/board/src/adapter/serial_reader.cpp) posts each parsed line here, and the simulator's walk
// `serial.dispatch.sv` feeds lines the same way (sim/scenarios/sim_scenarios_serial.cpp).
//
// Touches (`tap`, `drag`, `tap-text`, `type`) go through a second LVGL pointer input, the serial finger, with the
// panel's input hook (the touch callback at each edge, so the app counts the touch, E3, and a dark screen's wake
// overlay takes the first tap): nothing a finger couldn't do. A newer touch replaces one still running.
//
// Every command answers with one line `serial: <word>: <what happened>` once it is done (a touch after its release),
// which tools/device_run.py waits for. `type` and `wifi-join` never log what they type or join with.
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "app/model/serial_command.h"
#include "shared/port/scheduler.h"

namespace network {
class NetworkService;
}

namespace app {

struct SerialDispatchPorts {
  shared::Scheduler& scheduler;  // the main loop: the finger's release and moves, the restart
  std::function<void(std::string_view)> log;  // the answer lines
  // The input hook a touch edge goes through before LVGL takes it (board::set_touch_callback's): the start and the
  // end of each serial touch. nullptr: none.
  void (*on_touch_edge)() = nullptr;
  std::function<void()> log_memory;  // `memory`: one memory line
  // `wifi-join`: the network service that joins. nullptr: the command answers "no network service".
  network::NetworkService* network = nullptr;
  // The board's own actions, handed over by main (this component never requires the board): the restart (empty: none).
  std::function<void()> restart = {};
  // `erase-user-data` (test builds): erases every NVS namespace of the app and returns how many it could not erase.
  // Empty: not in this build.
  std::function<int32_t()> erase_user_data = {};
};

// Once, after LVGL is up (the main loop or the simulator); a second call replaces the ports.
void start_serial_dispatch(SerialDispatchPorts ports);

// Main loop only (the LVGL lock held). `log-dump` and `crash` are the serial reader's own: here they only log.
void run_serial_command(const SerialCommand& command);

}  // namespace app
