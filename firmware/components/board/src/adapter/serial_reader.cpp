// The console UART's reader task: one byte at a time into a line (as main/log_dump_command.cpp did before, from
// esp32-music-display's pattern_lock/adapter/uart_unlock_reader.cpp), then app::parse_serial_command.
#include "board/serial_reader.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <utility>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "logbook/adapter/device_logbook.h"
#include "sdkconfig.h"

namespace board {
namespace {

constexpr const char* kLogTag = "serial";
constexpr auto kConsoleUart = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
constexpr uint32_t kTaskStackBytes = 6 * 1024;  // print_log_dump formats with snprintf and reads through a Logbook
constexpr UBaseType_t kTaskPriority = 1;
constexpr uint32_t kReadTimeoutMs = 200;
constexpr uint32_t kCrashLogWaitMs = 100;  // the crash's own log line goes out on the UART before the abort

struct Reader {
  bool has_test_commands = false;
  std::function<void(app::SerialCommand)> on_command;
};

void run_line(const Reader& reader, std::string_view line) {
  if (line.empty()) return;
  std::optional<app::SerialCommand> command = app::parse_serial_command(line, reader.has_test_commands);
  if (!command) {
    ESP_LOGW(kLogTag, "not a command (%u bytes)", static_cast<unsigned>(line.size()));  // never the line itself
    return;
  }
  switch (command->kind) {
    case app::SerialCommandKind::log_dump:
      logbook::print_log_dump();
      return;
    case app::SerialCommandKind::crash:
      ESP_LOGE(kLogTag, "crash: a deliberate panic (test command)");
      vTaskDelay(pdMS_TO_TICKS(kCrashLogWaitMs));
      std::abort();
    default:
      reader.on_command(std::move(*command));
      return;
  }
}

void on_reader_started(void* argument) {
  const Reader& reader = *static_cast<const Reader*>(argument);
  std::array<char, app::kSerialLineMaxBytes> line{};
  size_t line_bytes = 0;
  bool is_line_dropped = false;
  for (;;) {
    uint8_t byte = 0;
    if (uart_read_bytes(kConsoleUart, &byte, 1, pdMS_TO_TICKS(kReadTimeoutMs)) != 1) continue;
    if (byte != '\n' && byte != '\r') {
      if (line_bytes < line.size()) {
        line[line_bytes++] = static_cast<char>(byte);
      } else {
        is_line_dropped = true;
      }
      continue;
    }
    if (is_line_dropped) {
      ESP_LOGW(kLogTag, "line dropped: over %u bytes", static_cast<unsigned>(app::kSerialLineMaxBytes));
    } else {
      run_line(reader, std::string_view(line.data(), line_bytes));
    }
    line_bytes = 0;
    is_line_dropped = false;
  }
}

}  // namespace

void start_serial_reader(bool has_test_commands, std::function<void(app::SerialCommand)> on_command) {
  if (!uart_is_driver_installed(kConsoleUart)) {
    ESP_LOGW(kLogTag, "serial commands off: the console UART has no driver");
    return;
  }
  auto* reader = new Reader{has_test_commands, std::move(on_command)};  // the task's, for good
  if (xTaskCreatePinnedToCore(on_reader_started, "serial", kTaskStackBytes, reader, kTaskPriority, nullptr, 1) !=
      pdPASS) {
    ESP_LOGW(kLogTag, "serial commands off: no task");
    delete reader;
    return;
  }
  ESP_LOGI(kLogTag, "serial commands on%s", has_test_commands ? ", test commands too" : "");
}

}  // namespace board
