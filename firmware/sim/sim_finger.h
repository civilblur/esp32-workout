#pragma once
// The simulator's finger: a pointer input device that a walk drives, so a screen can be used the way a person uses
// it (tap a word, type letters, drag a wheel) and what it reports can be checked.
#include <array>
#include <functional>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace sim {

// One step of a walk. In this order: tap the first visible label with exactly tap_text; tap the visible keyboard's key
// with exactly tap_key (the return key's word: "Sök", "Anslut", "Klar"); type type_text, a key tap per letter; drag from (x0, y0) to (x1, y1) over 300 ms; feed serial_line to the device's serial commands
// (app::parse_serial_command with test commands, then app::run_serial_command); then wait wait_ms; then expect_log
// must have been logged (sim_log) since the step began, expect_text must show and expect_no_text must not
// (app::find_label_centre), and shot (a PNG path, if any) is written.
struct SimStep {
  std::string tap_text;
  std::string tap_key;
  std::string type_text;
  std::optional<std::array<int32_t, 2>> tap_at;  // a tap at this point (a short one, unlike a drag that stays put)
  std::optional<std::array<int32_t, 4>> drag;  // x0 y0 x1 y1
  std::string drag_text;  // with drag: it starts on this visible text's centre instead and moves by (x1, y1)
  bool is_long_press = false;  // the drag holds still kLongPressMs first (a long press lifts a row, Task 9d)
  bool is_held = false;        // the drag ends with the finger still down (a mid-drag shot); is_release lifts it
  bool is_release = false;     // the finger, held by an earlier drag, lifts where it is (first in the step)
  bool is_round_trip = false;  // the drag goes back to where it began before the finger lifts (tap_guard.h)
  std::string serial_line;
  std::function<void()> run;  // the step's own action after the finger's (a request from the phone page)
  uint32_t wait_ms = 300;
  std::string expect_log;  // a line the step must have logged, else the walk fails
  std::string expect_text;
  std::string expect_no_text;
  std::string shot;
};

// Logs a line (stdout, "sim: <line>"), for the steps' expect_log.
void sim_log(std::string_view line);

// Makes the finger's input device (once). A walk makes it before its screen opens, as the panel's exists before any
// screen: a screen that watches every tap (a keyboard's tap outside its field) finds it.
void start_sim_finger();

// Runs the steps on the open scenario with the finger. Returns false (after set_sim_scenario_failed) at the first
// step that fails, e.g. a text it can't find.
bool run_sim_walk(std::span<const SimStep> steps);

}  // namespace sim
