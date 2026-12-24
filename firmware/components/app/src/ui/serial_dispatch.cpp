// run_serial_command: the serial finger (an LVGL pointer input, as esp32-music-display's
// pattern_lock/adapter/serial_finger.cpp) and the commands that act on the running app.
#include "app/serial_dispatch.h"

#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/find_label.h"
#include "lvgl.h"
#include "network/model/wifi_credentials.h"
#include "network/service/network_service.h"
#include "ui_kit/tap_guard.h"

namespace app {
namespace {

constexpr uint32_t kTapHoldMs = 80;
constexpr uint32_t kMoveStepMs = 16;    // about one LVGL input read a step
constexpr uint32_t kKeyGapMs = 60;      // between two key taps of `type`
constexpr uint32_t kRestartAfterMs = 300;  // the answer line goes out before a restart

struct SerialFinger {
  lv_indev_t* indev = nullptr;
  lv_point_t point{};
  bool is_pressed = false;
  bool is_read_pressed = false;  // what LVGL read last: an edge is told to the hook once, when LVGL reads it
  uint32_t touch_count = 0;      // tells a step meant for an older touch apart
};

SerialFinger finger;
std::unique_ptr<SerialDispatchPorts> dispatch_ports;  // a pointer: GCC's maybe-uninitialized trips on an optional

void log_answer(SerialCommandKind kind, std::string_view what) {
  if (!dispatch_ports || !dispatch_ports->log) return;
  std::string line = "serial: ";
  line += to_command_word(kind);
  line += ": ";
  line += what;
  dispatch_ports->log(line);
}

// A serial point is where it shows on the screen; LVGL turns what a pointer reads by the display's rotation
// (lv_indev.c, indev_pointer_proc), so it is turned back here first, as the panel's own coordinates are.
lv_point_t to_panel_point(lv_point_t point) {
  lv_display_t* display = lv_display_get_default();
  if (display == nullptr) return point;
  const int32_t last_x = lv_display_get_horizontal_resolution(display) - 1;
  const int32_t last_y = lv_display_get_vertical_resolution(display) - 1;
  switch (lv_display_get_rotation(display)) {
    case LV_DISPLAY_ROTATION_90: return {point.y, last_x - point.x};
    case LV_DISPLAY_ROTATION_180: return {last_x - point.x, last_y - point.y};
    case LV_DISPLAY_ROTATION_270: return {last_y - point.y, point.x};
    case LV_DISPLAY_ROTATION_0: break;
  }
  return point;
}

// LVGL's read of the serial finger (the LVGL task on the device): an edge goes to the panel's input hook first, as
// board.cpp's touch read does, so the app counts the touch before the tap's PRESSED.
void on_finger_read(lv_indev_t*, lv_indev_data_t* data) {
  if (finger.is_pressed != finger.is_read_pressed) {
    finger.is_read_pressed = finger.is_pressed;
    if (dispatch_ports && dispatch_ports->on_touch_edge != nullptr) dispatch_ports->on_touch_edge();
  }
  data->point = to_panel_point(finger.point);
  data->state = finger.is_read_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void start_finger_once() {
  if (finger.indev != nullptr) return;
  finger.indev = lv_indev_create();
  lv_indev_set_type(finger.indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(finger.indev, on_finger_read);
  lv_indev_set_display(finger.indev, lv_display_get_default());
  ui_kit::start_tap_guard(finger.indev);  // as the panel: a serial drag never ends as a tap
}

// Calls next once LVGL has read the finger's state as it is now (a press is never lifted before LVGL saw it, even
// when the main loop's jobs kept the LVGL task from reading for a while).
void after_read(uint32_t touch_count, std::function<void()> next) {
  if (finger.touch_count != touch_count) return;
  if (finger.is_read_pressed != finger.is_pressed) {
    dispatch_ports->scheduler.post_delayed_job(kMoveStepMs, [touch_count, next = std::move(next)]() mutable {
      after_read(touch_count, std::move(next));
    });
    return;
  }
  next();
}

// Presses at from, moves straight to to over move_ms, then lifts after kTapHoldMs; done once LVGL read the lift.
void start_touch(lv_point_t from, lv_point_t to, uint32_t move_ms, std::function<void()> done) {
  start_finger_once();
  finger.point = from;
  finger.is_pressed = true;
  const uint32_t touch_count = ++finger.touch_count;
  shared::Scheduler& scheduler = dispatch_ports->scheduler;
  const uint32_t step_count = move_ms / kMoveStepMs;
  for (uint32_t step = 1; step <= step_count; ++step) {
    const auto share = [step, step_count](int32_t from_px, int32_t to_px) -> int32_t {
      return from_px + (to_px - from_px) * static_cast<int32_t>(step) / static_cast<int32_t>(step_count);
    };
    const lv_point_t point{share(from.x, to.x), share(from.y, to.y)};
    scheduler.post_delayed_job(step * kMoveStepMs, [touch_count, point] {
      if (finger.touch_count == touch_count) finger.point = point;
    });
  }
  scheduler.post_delayed_job(move_ms + kTapHoldMs, [touch_count, to, done = std::move(done)]() mutable {
    after_read(touch_count, [touch_count, to, done = std::move(done)]() mutable {
      finger.point = to;
      finger.is_pressed = false;
      after_read(touch_count, std::move(done));
    });
  });
}

void start_tap(lv_point_t point, std::function<void()> done) { start_touch(point, point, 0, std::move(done)); }

// The length of the UTF-8 character at the start of text.
size_t get_char_length(std::string_view text) {
  const auto lead = static_cast<unsigned char>(text[0]);
  const size_t length = lead < 0x80 ? 1 : (lead >= 0xF0 ? 4 : (lead >= 0xE0 ? 3 : 2));
  return length < text.size() ? length : text.size();
}

// `type`: one key tap per letter on the keyboard as it shows when that letter comes (a page key tapped before, e.g.
// "123", changes what the next letters find).
void type_next(std::string rest, size_t typed_count) {
  if (rest.empty()) {
    log_answer(SerialCommandKind::type, std::to_string(typed_count) + " letters typed");
    return;
  }
  const std::string letter = rest.substr(0, get_char_length(rest));
  const std::optional<lv_point_t> key = find_key_centre(letter);
  if (!key) {
    // The letter is not logged: the text may be a password.
    log_answer(SerialCommandKind::type, "no key for letter " + std::to_string(typed_count + 1) + " on the keyboard shown");
    return;
  }
  start_tap(*key, [rest = rest.substr(letter.size()), typed_count] {
    dispatch_ports->scheduler.post_delayed_job(kKeyGapMs, [rest, typed_count] { type_next(rest, typed_count + 1); });
  });
}

std::string to_point_text(lv_point_t point) {
  return std::to_string(static_cast<int>(point.x)) + "," + std::to_string(static_cast<int>(point.y));
}

void restart_later() {
  if (dispatch_ports->restart) dispatch_ports->scheduler.post_delayed_job(kRestartAfterMs, dispatch_ports->restart);
}

void erase_user_data() {
  constexpr SerialCommandKind kKind = SerialCommandKind::erase_user_data;
  if (!dispatch_ports->erase_user_data) return log_answer(kKind, "not in this build");
  const int32_t failed_count = dispatch_ports->erase_user_data();
  if (failed_count > 0) return log_answer(kKind, std::to_string(failed_count) + " namespaces not erased");
  log_answer(kKind, "every namespace erased, restarting");
  restart_later();
}

void wifi_join(const SerialCommand& command) {
  if (dispatch_ports->network == nullptr) return log_answer(SerialCommandKind::wifi_join, "no network service");
  shared::Result<network::WifiCredentials> credentials = network::make_wifi_credentials(command.ssid, command.password);
  if (!credentials) return log_answer(SerialCommandKind::wifi_join, "not a network the device can join");
  dispatch_ports->network->start_join(std::move(*credentials));
  log_answer(SerialCommandKind::wifi_join, "joining");  // never the network or its password
}

}  // namespace

void start_serial_dispatch(SerialDispatchPorts ports) {
  dispatch_ports = std::make_unique<SerialDispatchPorts>(std::move(ports));
}

void run_serial_command(const SerialCommand& command) {
  if (!dispatch_ports) return;
  const SerialCommandKind kind = command.kind;
  switch (kind) {
    case SerialCommandKind::tap: {
      const lv_point_t point{command.numbers[0], command.numbers[1]};
      start_tap(point, [kind, point] { log_answer(kind, "tapped at " + to_point_text(point)); });
      return;
    }
    case SerialCommandKind::drag: {
      const lv_point_t from{command.numbers[0], command.numbers[1]};
      const lv_point_t to{command.numbers[2], command.numbers[3]};
      start_touch(from, to, static_cast<uint32_t>(command.numbers[4]), [kind, from, to] {
        log_answer(kind, "dragged from " + to_point_text(from) + " to " + to_point_text(to));
      });
      return;
    }
    case SerialCommandKind::tap_text: {
      const std::optional<lv_point_t> centre = find_label_centre(command.text);
      if (!centre) {
        log_answer(kind, command.text + " not shown");
        return;
      }
      start_tap(*centre, [kind, text = command.text, point = *centre] {
        log_answer(kind, text + " tapped at " + to_point_text(point));
      });
      return;
    }
    case SerialCommandKind::type:
      type_next(command.text, 0);
      return;
    case SerialCommandKind::memory:
      if (dispatch_ports->log_memory) dispatch_ports->log_memory();
      log_answer(kind, "logged");
      return;
    case SerialCommandKind::log_dump:
    case SerialCommandKind::crash:
      log_answer(kind, "the serial reader's own");
      return;
    case SerialCommandKind::wifi_join: return wifi_join(command);
    case SerialCommandKind::erase_user_data: return erase_user_data();
  }
}

}  // namespace app
