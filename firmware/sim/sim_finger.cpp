#include "sim_finger.h"

#include <cstdio>
#include <string>
#include <vector>

#include "app/find_label.h"
#include "app/model/serial_command.h"
#include "app/serial_dispatch.h"
#include "lvgl.h"
#include "sim_display.h"
#include "ui_kit/tap_guard.h"

namespace sim {
namespace {

constexpr uint32_t kFrameMs = 16;
constexpr uint32_t kTapHoldMs = 100;
constexpr uint32_t kDragMs = 300;
constexpr uint32_t kLongPressMs = 700;  // past LVGL's long-press time (400 ms)
constexpr uint32_t kDragHoldMs = 150;  // still at the end before the release, so the wheel does not fling on

struct Finger {
  lv_point_t point{0, 0};
  bool is_pressed = false;
};

Finger finger;
std::vector<std::string> logged;

// The finger is where its words show on the screen; the panel reports that place as it shows it, turned with the
// screen rotation (sim_display.h), and LVGL turns the point back itself: a walk on a turned screen checks that the
// touch follows the picture.
void on_finger_read(lv_indev_t*, lv_indev_data_t* data) {
  const std::array<int32_t, 2> panel = to_sim_panel_point(finger.point.x, finger.point.y);
  data->point = {panel[0], panel[1]};
  data->state = finger.is_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void run_ms(uint32_t duration_ms) {
  for (uint32_t elapsed_ms = 0; elapsed_ms < duration_ms; elapsed_ms += kFrameMs) {
    lv_timer_handler();
    lv_tick_inc(kFrameMs);
  }
}

void start_finger_once() {
  static bool is_started = false;
  if (is_started) return;
  is_started = true;
  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, on_finger_read);
  ui_kit::start_tap_guard(indev);  // as the panel: a drag never ends as a tap
}

void tap(lv_point_t point) {
  finger = {point, true};
  run_ms(kTapHoldMs);
  finger.is_pressed = false;
  run_ms(kTapHoldMs);
}

// The finger moves in a straight line from (x0, y0) to (x1, y1) over kDragMs, a point a frame.
void move(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  for (uint32_t elapsed_ms = kFrameMs; elapsed_ms <= kDragMs; elapsed_ms += kFrameMs) {
    finger.point = {x0 + (x1 - x0) * static_cast<int32_t>(elapsed_ms) / static_cast<int32_t>(kDragMs),
                    y0 + (y1 - y0) * static_cast<int32_t>(elapsed_ms) / static_cast<int32_t>(kDragMs)};
    run_ms(kFrameMs);
  }
  finger.point = {x1, y1};
}

void drag(const std::array<int32_t, 4>& path, bool is_long_press, bool is_held, bool is_round_trip) {
  finger = {{path[0], path[1]}, true};
  run_ms(is_long_press ? kLongPressMs : kTapHoldMs);
  move(path[0], path[1], path[2], path[3]);
  if (is_round_trip) move(path[2], path[3], path[0], path[1]);
  run_ms(kDragHoldMs);
  if (is_held) return;
  finger.is_pressed = false;
  run_ms(kTapHoldMs);
}

// The length of the UTF-8 character at the start of text.
size_t get_char_length(std::string_view text) {
  const auto lead = static_cast<unsigned char>(text[0]);
  const size_t length = lead < 0x80 ? 1 : (lead >= 0xF0 ? 4 : (lead >= 0xE0 ? 3 : 2));
  return length < text.size() ? length : text.size();
}

bool fail(const std::string& reason) {
  set_sim_scenario_failed(reason);
  return false;
}

}  // namespace

void start_sim_finger() { start_finger_once(); }

void sim_log(std::string_view line) {
  std::printf("sim: %.*s\n", static_cast<int>(line.size()), line.data());
  logged.emplace_back(line);
}

bool run_sim_walk(std::span<const SimStep> steps) {
  start_finger_once();
  run_ms(300);
  size_t step_number = 0;
  for (const SimStep& step : steps) {
    ++step_number;
    const std::string where = "step " + std::to_string(step_number) + ": ";
    logged.clear();
    if (step.is_release) {
      finger.is_pressed = false;
      run_ms(kTapHoldMs);
    }
    if (!step.tap_text.empty()) {
      const auto centre = app::find_label_centre(step.tap_text);
      if (!centre) return fail(where + "no visible text '" + step.tap_text + "' to tap");
      tap(*centre);
    }
    if (step.tap_at) tap({(*step.tap_at)[0], (*step.tap_at)[1]});
    if (!step.tap_key.empty()) {
      const auto centre = app::find_key_centre(step.tap_key);
      if (!centre) return fail(where + "no key '" + step.tap_key + "' to tap");
      tap(*centre);
    }
    for (std::string_view rest = step.type_text; !rest.empty();) {
      const std::string_view letter = rest.substr(0, get_char_length(rest));
      const auto centre = app::find_key_centre(letter);
      if (!centre) return fail(where + "no key '" + std::string(letter) + "' to type");
      tap(*centre);
      rest.remove_prefix(letter.size());
    }
    if (step.drag && !step.drag_text.empty()) {
      const auto centre = app::find_label_centre(step.drag_text);
      if (!centre) return fail(where + "no visible text '" + step.drag_text + "' to drag");
      const std::array<int32_t, 4>& by = *step.drag;
      drag({centre->x, centre->y, centre->x + by[2], centre->y + by[3]}, step.is_long_press, step.is_held,
           step.is_round_trip);
    } else if (step.drag) {
      drag(*step.drag, step.is_long_press, step.is_held, step.is_round_trip);
    }
    if (!step.serial_line.empty()) {
      const auto command = app::parse_serial_command(step.serial_line, true);
      if (!command) return fail(where + "not a serial command: '" + step.serial_line + "'");
      app::run_serial_command(*command);
    }
    if (step.run) step.run();
    run_ms(step.wait_ms);
    if (!step.expect_log.empty()) {
      bool is_found = false;
      for (const std::string& line : logged) is_found = is_found || line.find(step.expect_log) != std::string::npos;
      if (!is_found) return fail(where + "expected the log line '" + step.expect_log + "'");
    }
    if (!step.expect_text.empty() && !app::find_label_centre(step.expect_text)) {
      return fail(where + "expected the text '" + step.expect_text + "' on the screen");
    }
    if (!step.expect_no_text.empty() && app::find_label_centre(step.expect_no_text)) {
      return fail(where + "the text '" + step.expect_no_text + "' is still on the screen");
    }
    if (!step.shot.empty() && !write_screen_png(step.shot)) return fail(where + "could not write " + step.shot);
  }
  return true;
}

}  // namespace sim
